import { fromWasm } from "./core.mjs";
import { openDb, readBoard, writeBoard } from "./storage.mjs";

const $ = id => document.getElementById(id);
const note = $("note"), input = $("task-input");
let db, core, snapshot = "", rawBackup = "", view = 0;
let ready = false, working = false, locked = false, noteTimer = null;
const dateNow = () => {
  const d = new Date();
  return [d.getFullYear(), String(d.getMonth()+1).padStart(2,"0"), String(d.getDate()).padStart(2,"0")].join("-");
};
function message(text = "", error = false) {
  $("status").textContent = text;
  $("status").classList.toggle("error", error);
}
function saveState(text) { $("save-state").textContent = text; }
function download(name, text, type = "text/plain;charset=utf-8") {
  const url = URL.createObjectURL(new Blob([text], {type}));
  const a = document.createElement("a");
  a.href = url; a.download = name; document.body.append(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30000);
}
function checkedDate() { return core.call(13); }
function reopen(data, today, day, category) {
  core.call(23);
  core.call(0, 0, data);
  core.call(7, 0, today);
  core.call(8, category);
  if (day && day <= today) core.call(26, 0, day);
}
function setControls(disabled) {
  document.querySelectorAll("#workspace button, #workspace input, #workspace select, #actions-menu button, #actions-menu input").forEach(el => {
    if (el.id === "day-input" || el.id === "import-file" || el.id === "task-input" || el.type === "checkbox" || el.matches("button,select")) {
      el.disabled = disabled;
    }
  });
  note.readOnly = disabled;
  if (!disabled) updateControlState();
}
function updateControlState() {
  $("undo").disabled = core.call(19) !== "1";
  $("today-button").hidden = checkedDate() === core.call(20);
  $("day-input").max = core.call(20);
}
// Rust computes every mutation and exports the portable board format. IndexedDB
// must confirm the write before UI success. On failure restore the Rust snapshot.
async function command(action, index = 0, value = "") {
  const today = core.call(20), day = checkedDate(), category = view;
  const old = snapshot;
  const result = core.call(action, index, value);
  const next = core.call(24);
  if (next !== old) {
    try {
      await writeBoard(db, old, next);
      snapshot = next;
      rawBackup = next;
    } catch (error) {
      reopen(old, today, day, category);
      if (error.conflict) locked = true;
      throw error;
    }
  }
  return result;
}
async function flushNote() {
  clearTimeout(noteTimer); noteTimer = null;
  if (note.value === core.call(18)) {
    saveState("已保存");
    return;
  }
  saveState("保存中…");
  await command(4, 0, note.value);
  saveState("已保存");
}
async function ensureToday() {
  const today = dateNow();
  if (today !== core.call(20)) {
    await command(7, 0, today);
    note.value = core.call(18);
  }
}
function render({resetNote = false} = {}) {
  $("today-date").textContent = new Intl.DateTimeFormat("zh-CN", {dateStyle:"full"}).format(new Date(core.call(20)+"T12:00:00"));
  $("metrics").textContent = core.call(17).split(" · ")[0];
  $("view-select").value = String(view);
  const list = $("task-list"); list.replaceChildren();
  const count = Number(core.call(5));
  $("empty").hidden = count !== 0;
  $("empty").textContent = view === 3 ? "还没有已完成任务。" : view === 0 ? "今天还没有待办。" : "还没有待办。";
  for (let i = 0; i < count; i++) {
    const row = core.call(6, i), done = row[0] === "+", focus = row[1] === "*", scope = Number(row[2]), title = core.call(21,i);
    const li = document.createElement("li");
    li.className = "task" + (done ? " done" : "") + (focus ? " focus" : "");
    const main = document.createElement("label"); main.className = "task-main";
    const check = document.createElement("input"); check.type = "checkbox"; check.checked = done;
    check.setAttribute("aria-label", (done ? "恢复 " : "完成 ") + title);
    check.onchange = () => run(() => command(2,i));
    const span = document.createElement("span");
    span.textContent = row.slice(3);
    main.append(check,span); li.append(main);
    const menu = document.createElement("details"); menu.className = "menu task-menu";
    const menuButton = document.createElement("summary"); menuButton.textContent = "···"; menuButton.setAttribute("aria-label","任务操作 "+title); menuButton.title = "任务操作";
    const controls = document.createElement("div"); controls.className = "menu-content";
    if (!done && scope === 0) {
      const star = document.createElement("button"); star.type = "button"; star.className = "star";
      star.textContent = focus ? "★" : "☆"; star.setAttribute("aria-label",(focus?"取消重点 ":"设为重点 ")+title);
      star.setAttribute("aria-pressed",String(focus)); star.onclick = () => run(() => command(9,i));
      li.append(star);
    }
    const move = document.createElement("select"); move.setAttribute("aria-label","移动 "+title);
    for (const [n,label] of ["今天","本周","以后"].entries()) {
      const option = document.createElement("option"); option.value=String(n); option.textContent=label; move.append(option);
    }
    move.value=String(scope); move.onchange=()=>{menu.open=false;run(()=>command(10,i,move.value));};
    controls.append(move);
    const edit = document.createElement("button"); edit.type="button"; edit.textContent="编辑";
    edit.setAttribute("aria-label","编辑 "+title);
    edit.onclick=()=>{menu.open=false;editTask(i,title);};
    const del = document.createElement("button"); del.type="button"; del.textContent="删除";
    del.setAttribute("aria-label","删除 "+title);
    del.onclick=()=>{menu.open=false;if(confirm("删除这个任务？可撤销最近一次删除。")) run(()=>command(3,i));};
    controls.append(edit,del); menu.append(menuButton,controls); li.append(menu); list.append(li);
  }
  $("day-input").value = checkedDate();
  if (resetNote) note.value = core.call(18);
  updateControlState();
}
async function run(fn, {resetNote = false, renderAfter = true} = {}) {
  if (!ready || locked || working) return false;
  working = true; setControls(true); message("");
  try {
    await flushNote();
    await ensureToday();
    await fn();
    if (renderAfter) render({resetNote});
    saveState("已保存"); return true;
  } catch (err) {
    message(err?.message || String(err), true);
    saveState(note.value === core.call(18) ? "操作未保存" : "记录未保存");
    if (!locked && renderAfter) render();
    if (locked) {
      $("fatal").hidden = false;
      $("fatal-text").textContent = "检测到其他标签页修改。请复制当前未保存的工作记录，再刷新页面。";
      note.readOnly = false;
    }
    return false;
  } finally {
    working = false;
    if (!locked) setControls(false);
    else note.readOnly = false;
  }
}
function editTask(index,title) {
  if (working || locked) return;
  const dlg=$("edit-dialog"), field=$("edit-input");
  field.value=title; dlg.returnValue="cancel";
  dlg.onclose=()=>{if(dlg.returnValue==="save")run(()=>command(22,index,field.value));};
  dlg.showModal(); field.focus(); field.select();
}
note.addEventListener("input",()=>{
  saveState("待保存");
  clearTimeout(noteTimer);
  noteTimer=setTimeout(autoSave,250);
});
function autoSave() {
  if (!ready || locked) return;
  if (working) {noteTimer=setTimeout(autoSave,150);return;}
  run(async()=>{}, {renderAfter:false});
}
$("add-form").addEventListener("submit",async e=>{
  e.preventDefault();
  if (!input.value.trim()) return;
  const value=input.value;
  const ok=await run(()=>command(1,0,value));
  if(ok){input.value=""; input.focus();}
});
$("view-select").onchange=()=>run(async()=>{
  const next=Number($("view-select").value); await command(8,next); view=next;
});
$("undo").onclick=()=>run(()=>command(11));
$("today-button").onclick=()=>run(()=>command(12,1),{resetNote:true});
$("day-input").onchange=()=>{const value=$("day-input").value; if(value)run(()=>command(26,0,value),{resetNote:true});};
$("copy-report").onclick=()=>run(async()=>{
  const report=core.call(14);
  try { await navigator.clipboard.writeText(report); message("已复制 Markdown 总结"); }
  catch { download("Daydesk-"+checkedDate()+".md",report,"text/markdown;charset=utf-8"); message("剪贴板不可用，已下载 Markdown 文件"); }
});
$("download-report").onclick=()=>run(()=>{download("Daydesk-"+checkedDate()+".md",core.call(14),"text/markdown;charset=utf-8"); message("已下载 Markdown 总结");});
$("export").onclick=()=>run(()=>{download("Daydesk-"+dateNow()+".txt",core.call(24));message("已导出 Daydesk 备份");});
$("import").onclick=()=>{$("import-file").click();};
$("import-file").onchange=async e=>{
  const file=e.target.files[0]; e.target.value="";
  if(!file)return;
  if(file.size>8*1024*1024){message("备份文件过大（最多 8 MB）",true);return;}
  if(!confirm("导入将替换当前工作台。当前数据会保留为上一版本。继续吗？"))return;
  try{const contents=await file.text(); await run(()=>command(25,0,contents),{resetNote:true});}
  catch(err){message(err.message,true);}
};
$("restore").onclick=()=>run(async()=>{
  const record=await readBoard(db);
  if(!record.previous)throw new Error("暂无上一版本可恢复");
  if(confirm("恢复上一次修改前的工作台？当前版本会成为备份。")) await command(25,0,record.previous);
},{resetNote:true});
$("retry").onclick=()=>location.reload();
$("export-raw").onclick=()=>download("Daydesk-recovery.txt",rawBackup);
window.addEventListener("beforeunload",e=>{
  if(ready && (working || note.value !== core.call(18))){e.preventDefault();e.returnValue="";}
});
document.addEventListener("visibilitychange",()=>{
  if(ready && document.hidden && note.value!==core.call(18))autoSave();
  if(ready && !document.hidden && dateNow()!==core.call(20))run(async()=>{}, {resetNote:true});
});
setInterval(()=>{if(ready && !document.hidden && dateNow()!==core.call(20))run(async()=>{}, {resetNote:true});},30000);
async function start() {
  try {
    db=await openDb();
    const record=await readBoard(db);
    rawBackup=typeof record.current==="string" ? record.current : "";
    snapshot=rawBackup;
    const res=await fetch("./daydesk.wasm");
    if(!res.ok)throw new Error("Rust 核心下载失败");
    core=await fromWasm(await res.arrayBuffer());
    core.call(0,0,snapshot);
    core.call(7,0,dateNow());
    const current=core.call(24);
    if(current!==snapshot){await writeBoard(db,snapshot,current);snapshot=current;rawBackup=current;}
    ready=true; $("workspace").hidden=false; render({resetNote:true}); setControls(false); message("");
    if("serviceWorker" in navigator){
      navigator.serviceWorker.register("./sw.js").then(()=>navigator.serviceWorker.ready).then(()=>{
        $("offline").textContent="本地保存 · 离线可用";
      }).catch(()=>{$("offline").textContent="本地保存";});
    }
  } catch(err) {
    ready=false; $("fatal").hidden=false; $("fatal-text").textContent="无法打开工作台："+(err?.message||String(err))+"。原始数据不会被覆盖。";
    $("export-raw").hidden=!rawBackup; message("启动失败",true);
  }
}
document.addEventListener("click", event => {
  document.querySelectorAll("details.menu[open]").forEach(menu => {
    if (!menu.contains(event.target) || (menu.id === "actions-menu" && event.target.closest("button,a"))) menu.open=false;
  });
});
document.addEventListener("keydown", event => {
  if (event.key === "Escape") document.querySelectorAll("details.menu[open]").forEach(menu => menu.open=false);
});
start();
