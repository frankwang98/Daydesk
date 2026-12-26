use std::{
    cell::RefCell,
    collections::BTreeMap,
    ffi::{c_char, CStr, CString},
};
#[cfg(not(target_arch = "wasm32"))]
use std::{
    fs::{self, File, OpenOptions},
    io::{self, Write},
    path::{Path, PathBuf},
};

const TODAY: u8 = 0;
const HISTORY: u8 = 3;
const LEGACY: &str = "legacy";

#[derive(Clone, Debug, PartialEq, Eq)]
struct Task {
    title: String,
    scope: u8,
    focus: bool,
    done: String, // YYYY-MM-DD, legacy, or empty (open)
}

#[derive(Default, Clone, Debug, PartialEq, Eq)]
struct Board {
    tasks: Vec<Task>,
    notes: BTreeMap<String, String>,
    undo: Option<Task>, // persisted one-step undo
}

fn escape(s: &str) -> String {
    let mut out = String::new();
    for c in s.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            _ => out.push(c),
        }
    }
    out
}

fn unescape(s: &str) -> Option<String> {
    let mut out = String::new();
    let mut chars = s.chars();
    while let Some(c) = chars.next() {
        if c == '\\' {
            out.push(match chars.next()? {
                '\\' => '\\',
                'n' => '\n',
                'r' => '\r',
                't' => '\t',
                _ => return None,
            })
        } else {
            out.push(c);
        }
    }
    Some(out)
}

fn days_in_month(year: u32, month: u32) -> u32 {
    match month {
        1 | 3 | 5 | 7 | 8 | 10 | 12 => 31,
        4 | 6 | 9 | 11 => 30,
        2 if year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) => 29,
        2 => 28,
        _ => 0,
    }
}

fn date_parts(s: &str) -> Option<(u32, u32, u32)> {
    if s.len() != 10 {
        return None;
    }
    let mut p = s.split('-');
    let a = p.next()?;
    let b = p.next()?;
    let c = p.next()?;
    if p.next().is_some()
        || a.len() != 4
        || b.len() != 2
        || c.len() != 2
        || ![a, b, c]
            .iter()
            .all(|s| s.bytes().all(|n| n.is_ascii_digit()))
    {
        return None;
    }
    let (y, m, d) = (a.parse().ok()?, b.parse().ok()?, c.parse().ok()?);
    if y == 0 || d == 0 || d > days_in_month(y, m) {
        return None;
    }
    Some((y, m, d))
}
fn shift_date(s: &str, next: bool) -> Option<String> {
    let (mut y, mut m, mut d) = date_parts(s)?;
    if next {
        if d < days_in_month(y, m) {
            d += 1;
        } else {
            d = 1;
            if m == 12 {
                y += 1;
                m = 1;
            } else {
                m += 1;
            }
        }
    } else if d > 1 {
        d -= 1;
    } else {
        if m == 1 {
            y = y.checked_sub(1)?;
            m = 12;
        } else {
            m -= 1;
        }
        d = days_in_month(y, m);
    }
    if !(1..=9999).contains(&y) {
        return None;
    }
    Some(format!("{y:04}-{m:02}-{d:02}"))
}

fn valid_title(s: &str) -> bool {
    !s.trim().is_empty() && !s.contains(['\r', '\n', '\0'])
}

impl Task {
    fn record(&self, kind: char) -> String {
        format!(
            "{kind}\t{}\t{}\t{}\t{}\n",
            self.scope,
            u8::from(self.focus),
            self.done,
            escape(&self.title)
        )
    }
    fn parse(parts: &[&str]) -> Option<Self> {
        if parts.len() != 4 {
            return None;
        }
        let scope = parts[0].parse::<u8>().ok()?;
        if scope > 2 {
            return None;
        }
        let focus = match parts[1] {
            "0" => false,
            "1" => true,
            _ => return None,
        };
        let done = parts[2].to_owned();
        if !done.is_empty() && done != LEGACY && date_parts(&done).is_none() {
            return None;
        }
        let title = unescape(parts[3])?;
        if !valid_title(&title) || (focus && (scope != TODAY || !done.is_empty())) {
            return None;
        }
        Some(Self {
            title,
            scope,
            focus,
            done,
        })
    }
}

impl Board {
    fn encode(&self) -> String {
        let mut out = String::from("Daydesk/2\n");
        for t in &self.tasks {
            out.push_str(&t.record('T'));
        }
        if let Some(t) = &self.undo {
            out.push_str(&t.record('U'));
        }
        for (date, note) in &self.notes {
            out.push_str(&format!("N\t{date}\t{}\n", escape(note)));
        }
        out
    }
    fn decode(data: &str) -> Option<Self> {
        if data.contains('\0') {
            return None;
        }
        if data.starts_with("Daydesk/1\n") {
            let (head, note) = data.split_once("\n\n")?;
            let mut board = Self::default();
            for line in head.lines().skip(1) {
                let done = match line.as_bytes().first()? {
                    b'+' => LEGACY,
                    b'-' => "",
                    _ => return None,
                };
                let title = line[1..].to_owned();
                if !valid_title(&title) {
                    return None;
                }
                board.tasks.push(Task {
                    title,
                    scope: TODAY,
                    focus: false,
                    done: done.into(),
                });
            }
            if !note.is_empty() {
                board.notes.insert(LEGACY.into(), note.into());
            }
            return Some(board);
        }
        let mut lines = data.lines();
        if lines.next()? != "Daydesk/2" {
            return None;
        }
        let mut board = Self::default();
        for line in lines {
            let f: Vec<_> = line.split('\t').collect();
            match f.first()? {
                &"T" => board.tasks.push(Task::parse(&f[1..])?),
                &"U" if board.undo.is_none() => board.undo = Some(Task::parse(&f[1..])?),
                &"N" if f.len() == 3 && (f[1] == LEGACY || date_parts(f[1]).is_some()) => {
                    if board.notes.insert(f[1].into(), unescape(f[2])?).is_some() {
                        return None;
                    }
                }
                _ => return None,
            }
        }
        if board.tasks.iter().filter(|t| t.focus).count() > 3 {
            return None;
        }
        Some(board)
    }
    fn indices(&self, view: u8, today: &str) -> Vec<usize> {
        let mut v: Vec<_> = self
            .tasks
            .iter()
            .enumerate()
            .filter(|(_, t)| {
                if view == HISTORY {
                    !t.done.is_empty()
                } else {
                    t.scope == view && (t.done.is_empty() || t.done == today)
                }
            })
            .map(|(i, _)| i)
            .collect();
        if view == HISTORY {
            v.sort_by(|&a, &b| self.tasks[b].done.cmp(&self.tasks[a].done));
        } else {
            v.sort_by_key(|&i| (!self.tasks[i].focus, !self.tasks[i].done.is_empty()));
        }
        v
    }
    fn report(&self, date: &str, today: &str) -> String {
        let mut s = format!("# 工作记录 · {date}\n\n## 已完成\n");
        let completed: Vec<_> = self.tasks.iter().filter(|t| t.done == date).collect();
        if completed.is_empty() {
            s.push_str("- 暂无\n");
        }
        for t in completed {
            s.push_str(&format!("- [x] {}\n", t.title));
        }
        if date == today {
            s.push_str("\n## 待继续\n");
            let pending: Vec<_> = self
                .tasks
                .iter()
                .filter(|t| t.scope == TODAY && t.done.is_empty())
                .collect();
            if pending.is_empty() {
                s.push_str("- 暂无\n");
            }
            for t in pending {
                s.push_str(&format!(
                    "- [ ] {}{}\n",
                    if t.focus { "重点：" } else { "" },
                    t.title
                ));
            }
        }
        s.push_str("\n## 工作记录\n");
        if let Some(note) = self.notes.get(date) {
            s.push_str(note);
        }
        if !s.ends_with('\n') {
            s.push('\n');
        }
        s
    }
}

#[cfg(not(target_arch = "wasm32"))]
fn side(path: &Path, suffix: &str) -> PathBuf {
    let mut p = path.as_os_str().to_os_string();
    p.push(suffix);
    p.into()
}
#[cfg(not(target_arch = "wasm32"))]
fn atomic_write(path: &Path, data: &str) -> io::Result<()> {
    let tmp = side(path, ".tmp");
    let mut options = OpenOptions::new();
    options.write(true).create(true).truncate(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        options.mode(0o600);
    }
    let mut f = options.open(&tmp)?;
    f.write_all(data.as_bytes())?;
    f.sync_all()?;
    drop(f);
    fs::rename(&tmp, path)?;
    #[cfg(unix)]
    if let Some(parent) = path.parent() {
        let _ = File::open(parent).and_then(|d| d.sync_all());
    }
    Ok(())
}

struct Store {
    #[cfg(not(target_arch = "wasm32"))]
    path: PathBuf,
    #[cfg(not(target_arch = "wasm32"))]
    _lock: File,
    board: Board,
    today: String,
    day: String,
    view: u8,
}
impl Store {
    #[cfg(not(target_arch = "wasm32"))]
    fn open(path: PathBuf) -> Result<Self, String> {
        let lock = OpenOptions::new()
            .read(true)
            .write(true)
            .create(true)
            .truncate(false)
            .open(side(&path, ".lock"))
            .map_err(|e| format!("无法打开数据锁：{e}"))?;
        lock.try_lock()
            .map_err(|e| format!("Daydesk 数据正在使用，或无法加锁。请关闭其他实例后重试：{e}"))?;
        let board = match fs::read_to_string(&path) {
            Ok(s) => {
                let b = Board::decode(&s)
                    .ok_or("数据格式无效；原文件未改动。可按 README 从备份恢复。")?;
                let legacy = side(&path, ".v1.bak");
                if s.starts_with("Daydesk/1\n") && !legacy.exists() {
                    atomic_write(&legacy, &s).map_err(|e| format!("迁移备份失败：{e}"))?;
                }
                b
            }
            Err(e) if e.kind() == io::ErrorKind::NotFound => Board::default(),
            Err(e) => return Err(format!("读取失败：{e}")),
        };
        Ok(Self {
            path,
            _lock: lock,
            board,
            today: String::new(),
            day: String::new(),
            view: TODAY,
        })
    }
    #[cfg(target_arch = "wasm32")]
    fn open_web(data: &str) -> Result<Self, String> {
        let board = if data.is_empty() {
            Board::default()
        } else {
            Board::decode(data).ok_or("数据格式无效；原数据未改动")?
        };
        Ok(Self {
            board,
            today: String::new(),
            day: String::new(),
            view: TODAY,
        })
    }
    fn commit(&mut self, next: Board) -> Result<(), String> {
        if self.board == next {
            return Ok(());
        }
        #[cfg(not(target_arch = "wasm32"))]
        let result = (|| -> io::Result<()> {
            // The existing on-disk state remains untouched if backup or replacement fails.
            match fs::read_to_string(&self.path) {
                Ok(old) => atomic_write(&side(&self.path, ".previous.bak"), &old)?,
                Err(e) if e.kind() == io::ErrorKind::NotFound => {}
                Err(e) => return Err(e),
            }
            atomic_write(&self.path, &next.encode())
        })();
        #[cfg(not(target_arch = "wasm32"))]
        result.map_err(|e| format!("保存失败：{e}"))?;
        self.board = next;
        Ok(())
    }
    fn current_note(&self) -> String {
        self.board.notes.get(&self.day).cloned().unwrap_or_default()
    }
    fn set_today(&mut self, value: &str) -> Result<String, String> {
        if date_parts(value).is_none() {
            return Err("日期无效".into());
        }
        // Existing v1 note becomes the first dated note; v1 backup remains untouched.
        if let Some(note) = self.board.notes.get(LEGACY).cloned() {
            let mut next = self.board.clone();
            next.notes.remove(LEGACY);
            let entry = next.notes.entry(value.into()).or_default();
            if !entry.is_empty() {
                entry.push_str("\n\n");
            }
            entry.push_str(&note);
            self.commit(next)?;
        }
        if self.day.is_empty() || self.day == self.today {
            self.day = value.into();
        }
        self.today = value.into();
        Ok(self.current_note())
    }
    fn dispatch(&mut self, action: i32, index: usize, value: &str) -> Result<String, String> {
        if action == 7 {
            return self.set_today(value);
        }
        if self.today.is_empty() {
            return Err("工作台日期尚未初始化".into());
        }
        let indices = self.board.indices(self.view, &self.today);
        match action {
            5 => return Ok(indices.len().to_string()),
            6 => {
                let t = &self.board.tasks[*indices.get(index).ok_or("任务不存在")?];
                let date = if self.view == HISTORY && !t.done.is_empty() {
                    format!(
                        " · {}",
                        if t.done == LEGACY {
                            "旧记录"
                        } else {
                            &t.done
                        }
                    )
                } else {
                    String::new()
                };
                return Ok(format!(
                    "{}{}{}{}{}",
                    if t.done.is_empty() { '-' } else { '+' },
                    if t.focus { '*' } else { ' ' },
                    t.scope,
                    t.title,
                    date
                ));
            }
            8 => {
                if index > 3 {
                    return Err("无效分类".into());
                }
                self.view = index as u8;
                return Ok(String::new());
            }
            12 => {
                let new_day = match index {
                    0 => shift_date(&self.day, false),
                    1 => Some(self.today.clone()),
                    2 => shift_date(&self.day, true).filter(|d| d <= &self.today),
                    _ => None,
                };
                if let Some(day) = new_day {
                    self.day = day;
                }
                return Ok(self.current_note());
            }
            13 => return Ok(self.day.clone()),
            14 => return Ok(self.board.report(&self.day, &self.today)),
            #[cfg(not(target_arch = "wasm32"))]
            15 => {
                atomic_write(&side(&self.path, ".manual.bak"), &self.board.encode())
                    .map_err(|e| format!("备份失败：{e}"))?;
                return Ok("已创建本地备份".into());
            }
            #[cfg(not(target_arch = "wasm32"))]
            16 => {
                let data = fs::read_to_string(side(&self.path, ".manual.bak"))
                    .map_err(|e| format!("无法读取手动备份：{e}"))?;
                let next = Board::decode(&data).ok_or("备份格式无效")?;
                self.commit(next)?;
                return Ok(self.current_note());
            }
            17 => {
                let today = self
                    .board
                    .tasks
                    .iter()
                    .filter(|t| t.done == self.today)
                    .count();
                let pending = self
                    .board
                    .tasks
                    .iter()
                    .filter(|t| t.scope == TODAY && t.done.is_empty())
                    .count();
                let focus = self.board.tasks.iter().filter(|t| t.focus).count();
                return Ok(format!(
                    "今日完成 {today} · 待办 {pending} · 重点 {focus}/3"
                ));
            }
            18 => return Ok(self.current_note()),
            19 => return Ok(if self.board.undo.is_some() { "1" } else { "0" }.into()),
            20 => return Ok(self.today.clone()),
            #[cfg(target_arch = "wasm32")]
            24 => return Ok(self.board.encode()),
            #[cfg(target_arch = "wasm32")]
            25 => {
                let mut next = Board::decode(value).ok_or("备份格式无效")?;
                if let Some(note) = next.notes.remove(LEGACY) {
                    let entry = next.notes.entry(self.today.clone()).or_default();
                    if !entry.is_empty() {
                        entry.push_str("\n\n");
                    }
                    entry.push_str(&note);
                }
                self.commit(next)?;
                return Ok(self.current_note());
            }
            #[cfg(target_arch = "wasm32")]
            26 => {
                if date_parts(value).is_none() || value > self.today.as_str() {
                    return Err("日期无效".into());
                }
                self.day = value.into();
                return Ok(self.current_note());
            }
            21 => {
                let t = &self.board.tasks[*indices.get(index).ok_or("任务不存在")?];
                return Ok(t.title.clone());
            }
            _ => {}
        }
        let mut next = self.board.clone();
        match action {
            1 => {
                let title = value.trim();
                if !valid_title(title) {
                    return Err("请输入单行待办".into());
                }
                let scope = if self.view == HISTORY {
                    TODAY
                } else {
                    self.view
                };
                next.tasks.insert(
                    0,
                    Task {
                        title: title.into(),
                        scope,
                        focus: false,
                        done: String::new(),
                    },
                );
            }
            4 => {
                if value.is_empty() {
                    next.notes.remove(&self.day);
                } else {
                    next.notes.insert(self.day.clone(), value.into());
                }
            }
            11 => {
                let mut t = next.undo.take().ok_or("没有可撤销的删除")?;
                if t.focus && next.tasks.iter().filter(|t| t.focus).count() >= 3 {
                    t.focus = false;
                }
                next.tasks.insert(0, t);
            }
            2 | 3 | 9 | 10 | 22 => {
                let i = *indices.get(index).ok_or("任务不存在")?;
                match action {
                    3 => next.undo = Some(next.tasks.remove(i)),
                    2 => {
                        let t = &mut next.tasks[i];
                        if t.done.is_empty() {
                            t.done = self.today.clone();
                            t.focus = false;
                        } else {
                            t.done.clear();
                        }
                    }
                    9 => {
                        let count = next.tasks.iter().filter(|t| t.focus).count();
                        let t = &mut next.tasks[i];
                        if !t.done.is_empty() || t.scope != TODAY {
                            return Err("仅今日未完成任务可设为重点".into());
                        }
                        if !t.focus && count >= 3 {
                            return Err("每天最多 3 项重点任务".into());
                        }
                        t.focus = !t.focus;
                    }
                    10 => {
                        let scope = value
                            .parse::<u8>()
                            .ok()
                            .filter(|v| *v <= 2)
                            .ok_or("无效分类")?;
                        let t = &mut next.tasks[i];
                        t.scope = scope;
                        if scope != TODAY {
                            t.focus = false;
                        }
                    }
                    22 => {
                        let title = value.trim();
                        if !valid_title(title) {
                            return Err("请输入单行待办".into());
                        }
                        next.tasks[i].title = title.into();
                    }
                    _ => unreachable!(),
                }
            }
            _ => return Err("无效操作".into()),
        }
        self.commit(next)?;
        Ok(String::new())
    }
}

thread_local! {
    static STORE: RefCell<Option<Store>> = const { RefCell::new(None) };
    static OUTPUT: RefCell<CString> = RefCell::new(CString::default());
}
fn dispatch(action: i32, index: usize, value: &str) -> Result<String, String> {
    STORE.with_borrow_mut(|slot| {
        if action == 0 {
            if slot.is_some() {
                return Err("工作台已加载".into());
            }
            #[cfg(not(target_arch = "wasm32"))]
            let store = Store::open(value.into())?;
            #[cfg(target_arch = "wasm32")]
            let store = Store::open_web(value)?;
            *slot = Some(store);
            return Ok(String::new());
        }
        if action == 23 {
            *slot = None;
            return Ok(String::new());
        }
        slot.as_mut()
            .ok_or("工作台未加载")?
            .dispatch(action, index, value)
    })
}

#[no_mangle]
unsafe extern "C" fn desk(action: i32, index: usize, value: *const c_char) -> *const c_char {
    // UI owns the input, copies the output immediately, and serializes calls on its main thread.
    let result = if value.is_null() {
        Err("无效参数".into())
    } else {
        match CStr::from_ptr(value).to_str() {
            Ok(s) => dispatch(action, index, s),
            Err(_) => Err("无法读取 UTF-8".into()),
        }
    };
    let reply = match result {
        Ok(s) => format!("={s}"),
        Err(s) => format!("!{s}"),
    };
    OUTPUT.with_borrow_mut(|out| {
        *out = CString::new(reply).unwrap_or_else(|_| CString::new("!数据包含无效字符").unwrap());
        out.as_ptr()
    })
}

// The browser passes UTF-8 input in owned WASM memory and copies the C ABI
// result before its next call. IndexedDB is the browser's persistence adapter.
#[cfg(target_arch = "wasm32")]
#[no_mangle]
pub extern "C" fn desk_alloc(len: usize) -> *mut u8 {
    Box::into_raw(vec![0u8; len].into_boxed_slice()) as *mut u8
}

#[cfg(target_arch = "wasm32")]
#[no_mangle]
pub unsafe extern "C" fn desk_free(ptr: *mut u8, len: usize) {
    if !ptr.is_null() {
        drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(ptr, len)));
    }
}

#[cfg(all(test, not(target_arch = "wasm32")))]
mod tests {
    use super::*;
    use std::sync::atomic::{AtomicUsize, Ordering};
    static NEXT: AtomicUsize = AtomicUsize::new(0);
    struct Fixture(PathBuf);
    impl Fixture {
        fn new() -> Self {
            let dir = std::env::temp_dir().join(format!(
                "daydesk-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
            fs::create_dir_all(&dir).unwrap();
            Self(dir)
        }
        fn path(&self) -> PathBuf {
            self.0.join("board.txt")
        }
        fn open(&self) -> Store {
            let mut s = Store::open(self.path()).unwrap();
            s.set_today("2026-12-26").unwrap();
            s
        }
    }
    impl Drop for Fixture {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }
    fn cmd(s: &mut Store, a: i32, i: usize, v: &str) -> String {
        s.dispatch(a, i, v).unwrap()
    }
    #[test]
    fn legacy_migration() {
        let f = Fixture::new();
        let original = "Daydesk/1\n-任务\n+旧完成\n\n日志\n字";
        fs::write(f.path(), original).unwrap();
        let s = f.open();
        assert_eq!(s.current_note(), "日志\n字");
        assert_eq!(s.board.tasks[1].done, LEGACY);
        assert_eq!(
            fs::read_to_string(side(&f.path(), ".v1.bak")).unwrap(),
            original
        );
        assert_eq!(
            Board::decode(&fs::read_to_string(f.path()).unwrap()),
            Some(s.board.clone())
        );
    }
    #[test]
    fn date_boundaries() {
        assert_eq!(
            shift_date("2028-02-28", true).as_deref(),
            Some("2028-02-29")
        );
        assert_eq!(
            shift_date("2027-01-01", false).as_deref(),
            Some("2026-12-31")
        );
        assert!(date_parts("2027-02-29").is_none());
        assert!(date_parts("2027-13-01").is_none());
    }
    #[test]
    fn focus_filter_edit_move_undo() {
        let f = Fixture::new();
        let mut s = f.open();
        for title in ["A", "B", "C", "D"] {
            cmd(&mut s, 1, 0, title);
        }
        for i in 0..3 {
            cmd(&mut s, 9, i, "");
        }
        assert!(s.dispatch(9, 3, "").is_err());
        cmd(&mut s, 22, 0, "edited");
        assert!(cmd(&mut s, 6, 0, "").ends_with("edited"));
        cmd(&mut s, 10, 0, "1");
        assert_eq!(cmd(&mut s, 5, 0, ""), "3");
        cmd(&mut s, 8, 1, "");
        assert_eq!(cmd(&mut s, 5, 0, ""), "1");
        cmd(&mut s, 3, 0, "");
        assert_eq!(cmd(&mut s, 19, 0, ""), "1");
        drop(s);
        let mut s = f.open();
        cmd(&mut s, 11, 0, "");
        cmd(&mut s, 8, 1, "");
        assert!(cmd(&mut s, 6, 0, "").ends_with("edited"));
        assert_eq!(cmd(&mut s, 19, 0, ""), "0");
    }
    #[test]
    fn rollover_report_history() {
        let f = Fixture::new();
        let mut s = f.open();
        cmd(&mut s, 1, 0, "完成联调");
        cmd(&mut s, 2, 0, "");
        cmd(&mut s, 1, 0, "明天继续");
        cmd(&mut s, 4, 0, "定位异常\n下一步：复现");
        assert!(cmd(&mut s, 14, 0, "").contains("完成联调"));
        s.set_today("2026-12-27").unwrap();
        assert_eq!(cmd(&mut s, 5, 0, ""), "1");
        assert!(s.current_note().is_empty());
        cmd(&mut s, 4, 0, "新一天");
        cmd(&mut s, 12, 0, "");
        assert_eq!(s.current_note(), "定位异常\n下一步：复现");
        assert!(cmd(&mut s, 14, 0, "").contains("完成联调"));
        assert!(!cmd(&mut s, 14, 0, "").contains("待继续"));
        cmd(&mut s, 8, 3, "");
        assert!(cmd(&mut s, 6, 0, "").contains("2026-12-26"));
    }
    #[test]
    fn backup_restore_and_lock() {
        let f = Fixture::new();
        let mut s = f.open();
        cmd(&mut s, 1, 0, "重要");
        assert!(Store::open(f.path()).is_err());
        cmd(&mut s, 15, 0, "");
        cmd(&mut s, 4, 0, "变动");
        cmd(&mut s, 3, 0, "");
        cmd(&mut s, 16, 0, "");
        assert_eq!(cmd(&mut s, 5, 0, ""), "1");
        assert!(s.current_note().is_empty());
        drop(s);
        assert_eq!(f.open().board.tasks[0].title, "重要");
    }
    #[test]
    fn corrupt_file_preserved() {
        let f = Fixture::new();
        fs::write(f.path(), "broken").unwrap();
        assert!(Store::open(f.path()).is_err());
        assert_eq!(fs::read_to_string(f.path()).unwrap(), "broken");
    }
    #[test]
    fn escape_round_trip() {
        let f = Fixture::new();
        let mut s = f.open();
        cmd(&mut s, 1, 0, "中文 ☕ \\a\tb");
        cmd(&mut s, 4, 0, "换行\n反斜杠\\\t回车\r");
        let b = s.board.clone();
        assert_eq!(Board::decode(&b.encode()), Some(b));
        assert!(s.dispatch(1, 0, "\n ").is_err());
    }
    #[test]
    fn failed_write_does_not_mutate_memory() {
        let f = Fixture::new();
        let mut s = f.open();
        cmd(&mut s, 1, 0, "原任务");
        fs::create_dir(side(&f.path(), ".tmp")).unwrap();
        assert!(s.dispatch(1, 0, "失败").is_err());
        assert_eq!(s.board.tasks.len(), 1);
        assert!(fs::read_to_string(f.path()).unwrap().contains("原任务"));
    }
    #[test]
    fn desktop_api() {
        fn call(a: i32, i: usize, s: &str) -> String {
            let v = CString::new(s).unwrap();
            unsafe { CStr::from_ptr(desk(a, i, v.as_ptr())) }
                .to_str()
                .unwrap()
                .into()
        }
        let f = Fixture::new();
        assert_eq!(call(0, 0, f.path().to_str().unwrap()), "=");
        assert_eq!(call(7, 0, "2026-12-26"), "=");
        assert_eq!(call(1, 0, "新任务"), "=");
        assert_eq!(call(6, 0, ""), "=- 0新任务");
        assert_eq!(call(9, 0, ""), "=");
        assert_eq!(call(6, 0, ""), "=-*0新任务");
        assert_eq!(call(4, 0, "记录"), "=");
        assert!(call(14, 0, "").contains("记录"));
        assert!(call(3, 99, "").starts_with('!'));
        assert_eq!(call(23, 0, ""), "=");
        assert_eq!(call(0, 0, f.path().to_str().unwrap()), "=");
        assert_eq!(call(7, 0, "2026-12-26"), "=记录");
        assert_eq!(call(23, 0, ""), "=");
    }
}
