// Store only the current and preceding Daydesk/2 snapshots in one transaction.
// The read/compare/write transaction prevents stale tabs from overwriting data.
const STORE = "board";
export function openDb() {
  return new Promise((resolve, reject) => {
    const req = indexedDB.open("daydesk-web:" + new URL(".", location.href).pathname, 1);
    req.onupgradeneeded = () => req.result.createObjectStore(STORE);
    req.onerror = () => reject(req.error);
    req.onblocked = () => reject(new Error("请关闭其他 Daydesk 标签页后重试"));
    req.onsuccess = () => {
      const db = req.result;
      db.onversionchange = () => db.close();
      resolve(db);
    };
  });
}
export function readBoard(db) {
  return new Promise((resolve, reject) => {
    const tx = db.transaction(STORE, "readonly");
    const req = tx.objectStore(STORE).get("state");
    tx.oncomplete = () => resolve(req.result || { current:"", previous:"" });
    tx.onabort = tx.onerror = () => reject(tx.error || req.error || new Error("读取本地数据失败"));
  });
}
export function writeBoard(db, expected, next) {
  return new Promise((resolve, reject) => {
    const tx = db.transaction(STORE, "readwrite");
    const store = tx.objectStore(STORE);
    const req = store.get("state");
    let conflict = false;
    req.onsuccess = () => {
      const old = req.result?.current || "";
      if (old !== expected) { conflict = true; tx.abort(); return; }
      if (next !== old) store.put({current:next, previous:old}, "state");
    };
    tx.oncomplete = () => resolve();
    tx.onabort = tx.onerror = () => {
      const error = conflict ? new Error("另一标签页已修改记录，请先保存未提交文字，再刷新。") : (tx.error || new Error("本地保存失败"));
      if (conflict) error.conflict = true;
      reject(error);
    };
  });
}
