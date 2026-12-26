// C ABI adapter shared by the browser and the Node WASM smoke test.
export async function fromWasm(bytes) {
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const { memory, desk, desk_alloc, desk_free } = instance.exports;
  const encode = new TextEncoder(), decode = new TextDecoder("utf-8", {fatal:true});
  return {
    call(action, index = 0, value = "") {
      if (value.includes("\0")) throw new Error("数据包含无效字符");
      const input = encode.encode(value + "\0");
      const p = desk_alloc(input.length);
      try {
        new Uint8Array(memory.buffer).set(input, p);
        const out = desk(action, index, p);
        const bytes = new Uint8Array(memory.buffer);
        const end = bytes.indexOf(0, out);
        if (end < 0) throw new Error("Rust 返回无效结果");
        const reply = decode.decode(bytes.subarray(out, end));
        if (reply[0] !== "=") throw new Error(reply.slice(1) || "操作失败");
        return reply.slice(1);
      } finally { desk_free(p, input.length); }
    }
  };
}
