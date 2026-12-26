use std::{
    cell::RefCell,
    ffi::{c_char, CStr, CString},
    fs, io,
    path::PathBuf,
};

#[derive(Default, Clone, Debug, PartialEq)]
struct Board {
    tasks: Vec<(bool, String)>,
    note: String,
}

impl Board {
    fn encode(&self) -> String {
        let mut data = String::from("Daydesk/1\n");
        for (done, title) in &self.tasks {
            data.push(if *done { '+' } else { '-' });
            data.push_str(title);
            data.push('\n');
        }
        data.push('\n');
        data.push_str(&self.note);
        data
    }

    fn decode(data: &str) -> Option<Self> {
        let (head, note) = data.split_once("\n\n")?;
        let mut lines = head.split('\n');
        if lines.next()? != "Daydesk/1" || data.contains('\0') {
            return None;
        }
        let mut tasks = vec![];
        for line in lines {
            let done = match line.as_bytes().first()? {
                b'+' => true,
                b'-' => false,
                _ => return None,
            };
            if line[1..].trim().is_empty() {
                return None;
            }
            tasks.push((done, line[1..].to_owned()));
        }
        Some(Self {
            tasks,
            note: note.into(),
        })
    }

    fn apply(&mut self, action: i32, index: usize, value: &str) -> Result<(), &'static str> {
        match action {
            1 => {
                let title = value.trim();
                if title.is_empty() || title.contains(['\r', '\n']) {
                    return Err("请输入单行待办");
                }
                self.tasks.insert(0, (false, title.into()));
            }
            2 if index < self.tasks.len() => self.tasks[index].0 ^= true,
            3 if index < self.tasks.len() => {
                self.tasks.remove(index);
            }
            4 => self.note = value.into(),
            _ => return Err("无效操作"),
        }
        Ok(())
    }
}

struct Store {
    path: PathBuf,
    board: Board,
}

impl Store {
    fn open(path: PathBuf) -> io::Result<Self> {
        let board = match fs::read_to_string(&path) {
            Ok(data) => Board::decode(&data).ok_or(io::ErrorKind::InvalidData)?,
            Err(e) if e.kind() == io::ErrorKind::NotFound => Board::default(),
            Err(e) => return Err(e),
        };
        Ok(Self { path, board })
    }

    fn update(&mut self, action: i32, index: usize, value: &str) -> Result<(), String> {
        let mut next = self.board.clone();
        next.apply(action, index, value)?;
        let temp = self.path.with_extension("tmp");
        fs::write(&temp, next.encode())
            .and_then(|_| fs::rename(temp, &self.path))
            .map_err(|e| format!("保存失败 {e}"))?;
        self.board = next;
        Ok(())
    }
}

// UI calls are serialized on the main thread. Returned text lives until the next call.
thread_local! {
    static STORE: RefCell<Option<Store>> = const { RefCell::new(None) };
    static OUTPUT: RefCell<CString> = RefCell::new(CString::default());
}

fn dispatch(action: i32, index: usize, value: &str) -> Result<String, String> {
    STORE.with_borrow_mut(|slot| {
        if action == 0 {
            *slot = Some(Store::open(value.into()).map_err(|e| format!("读取失败 {e}"))?);
        }
        let store = slot.as_mut().ok_or("工作台未加载")?;
        match action {
            0 => Ok(store.board.note.clone()),
            5 => Ok(store.board.tasks.len().to_string()),
            6 => Ok(store
                .board
                .tasks
                .get(index)
                .map(|(done, title)| format!("{}{title}", if *done { '+' } else { '-' }))
                .unwrap_or_default()),
            _ => store.update(action, index, value).map(|_| String::new()),
        }
    })
}

#[no_mangle]
unsafe extern "C" fn desk(action: i32, index: usize, value: *const c_char) -> *const c_char {
    let value = CStr::from_ptr(value).to_string_lossy();
    let reply = match dispatch(action, index, &value) {
        Ok(text) => format!("={text}"),
        Err(error) => format!("!{error}"),
    };
    OUTPUT.with_borrow_mut(|out| {
        *out = CString::new(reply).unwrap();
        out.as_ptr()
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn round_trip() {
        let mut b = Board::default();
        b.apply(1, 0, "  写日报 ").unwrap();
        b.apply(2, 0, "").unwrap();
        b.apply(4, 0, "中文\n\n+☕\n").unwrap();
        assert_eq!(Board::decode(&b.encode()), Some(b.clone()));
        assert_eq!(b.tasks[0], (true, "写日报".into()));
        b.apply(3, 0, "").unwrap();
        assert_eq!(Board::decode(&b.encode()), Some(b));
    }
    #[test]
    fn reject_invalid() {
        assert!(Board::decode("bad").is_none());
        let mut b = Board::default();
        assert!(b.apply(2, 0, "").is_err());
        assert!(b.apply(1, 0, " ").is_err());
        assert!(b.apply(1, 0, "x\ny").is_err());
    }
}

#[test]
fn persist_and_reopen() {
    let path = std::env::temp_dir().join(format!("daydesk-{}.txt", std::process::id()));
    let mut store = Store::open(path.clone()).unwrap();
    store.update(1, 0, "测试").unwrap();
    store.update(4, 0, "hello\nworld").unwrap();
    assert_eq!(Store::open(path.clone()).unwrap().board, store.board);
    fs::remove_file(path).unwrap();
}

#[test]
fn desktop_api_round_trip() {
    fn call(action: i32, index: usize, text: &str) -> String {
        let input = CString::new(text).unwrap();
        // The desktop clients copy the response before making another call.
        unsafe { CStr::from_ptr(desk(action, index, input.as_ptr())) }
            .to_str()
            .unwrap()
            .to_owned()
    }
    let dir = std::env::temp_dir().join(format!("Daydesk 测试 {}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let path = dir.join("board.txt");
    let name = path.to_str().unwrap();
    fs::write(&path, "Daydesk/1\n-旧待办\n\n原笔记").unwrap();
    assert_eq!(call(0, 0, name), "=原笔记");
    assert_eq!(call(1, 0, "新任务"), "=");
    assert_eq!(call(2, 1, ""), "=");
    assert_eq!(call(6, 1, ""), "=+旧待办");
    assert_eq!(call(3, 1, ""), "=");
    assert_eq!(call(4, 0, "第一行\n第二行"), "=");
    assert_eq!(call(0, 0, name), "=第一行\n第二行");
    assert_eq!(call(5, 0, ""), "=1");
    assert_eq!(call(6, 0, ""), "=-新任务");
    assert!(call(3, 2, "").starts_with('!'));
    fs::remove_file(path).unwrap();
    fs::remove_dir(dir).unwrap();
}
