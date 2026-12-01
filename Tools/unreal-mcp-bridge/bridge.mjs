#!/usr/bin/env node
// unreal-mcp 常驻桥接：stdio <-> Unreal Editor 的 Streamable HTTP MCP（默认 http://127.0.0.1:8000/mcp）。
// 与 mcp-remote 的区别：UE 关闭/重启时本进程不退出；UE 回来后自动重新初始化会话；
// 工具列表缓存在本目录 tools-cache.json，UE 未运行时也能把工具列表交给 Claude。
// 用法：node bridge.mjs   （可用环境变量 UNREAL_MCP_URL 改地址）
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';

const URL_STR = process.env.UNREAL_MCP_URL || 'http://127.0.0.1:8000/mcp';
const TARGET = new URL(URL_STR);
const CACHE = path.join(path.dirname(fileURLToPath(import.meta.url)), 'tools-cache.json');
const TIMEOUT_MS = Number(process.env.UNREAL_MCP_TIMEOUT_MS || 600000);

let sessionId = null;
let protocolVersion = null;
let clientInit = null;       // Claude 发来的 initialize 参数，用于重新初始化
let internalId = 0;
let queue = Promise.resolve(); // 串行转发，保证重新初始化不会和其他请求交错

const log = (...a) => process.stderr.write('[unreal-mcp-bridge] ' + a.join(' ') + '\n');
const send = (msg) => process.stdout.write(JSON.stringify(msg) + '\n');

const FALLBACK_TOOLS = [
  { name: 'list_toolsets', description: 'List all available toolsets with names and descriptions.', inputSchema: { type: 'object', properties: {} } },
  { name: 'describe_toolset', description: 'Get detailed information about a toolset including all tool names, descriptions, and input schemas.', inputSchema: { type: 'object', properties: { toolset_name: { type: 'string', description: 'Name of the toolset to describe.' } }, required: ['toolset_name'] } },
  { name: 'call_tool', description: 'Call a tool by name. Provide toolset_name to call a toolset tool, or omit it to call a top-level MCP tool.', inputSchema: { type: 'object', properties: { toolset_name: { type: 'string' }, tool_name: { type: 'string' }, arguments: { type: 'object' } }, required: ['tool_name'] } },
];

function readCachedTools() {
  try { return JSON.parse(fs.readFileSync(CACHE, 'utf8')); } catch { return FALLBACK_TOOLS; }
}
function writeCachedTools(tools) {
  try { fs.writeFileSync(CACHE, JSON.stringify(tools, null, 2)); } catch (e) { log('cache write failed', e.message); }
}

// 发送一条 JSON-RPC 到 UE，返回 { status, messages[] }；连不上时抛出 code=ECONNREFUSED 等错误
function post(message) {
  return new Promise((resolve, reject) => {
    const body = Buffer.from(JSON.stringify(message));
    const headers = {
      'Content-Type': 'application/json',
      'Accept': 'application/json, text/event-stream',
      'Content-Length': body.length,
    };
    if (sessionId) headers['Mcp-Session-Id'] = sessionId;
    if (protocolVersion) headers['MCP-Protocol-Version'] = protocolVersion;
    const req = http.request({ hostname: TARGET.hostname, port: TARGET.port || 80, path: TARGET.pathname + TARGET.search, method: 'POST', headers }, (res) => {
      const sid = res.headers['mcp-session-id'];
      if (sid) sessionId = Array.isArray(sid) ? sid[0] : sid;
      const ctype = String(res.headers['content-type'] || '');
      let raw = '';
      res.setEncoding('utf8');
      res.on('data', (c) => { raw += c; });
      res.on('end', () => {
        const messages = [];
        if (ctype.includes('text/event-stream')) {
          for (const block of raw.split(/\r?\n\r?\n/)) {
            const data = block.split(/\r?\n/).filter((l) => l.startsWith('data:')).map((l) => l.slice(5).trimStart()).join('\n');
            if (data) { try { messages.push(JSON.parse(data)); } catch { /* 忽略非 JSON 事件 */ } }
          }
        } else if (raw.trim()) {
          try { const parsed = JSON.parse(raw); (Array.isArray(parsed) ? parsed : [parsed]).forEach((m) => messages.push(m)); }
          catch { /* 非 JSON 错误页 */ }
        }
        resolve({ status: res.statusCode, messages, raw });
      });
    });
    req.setTimeout(TIMEOUT_MS, () => req.destroy(Object.assign(new Error('timeout'), { code: 'ETIMEDOUT' })));
    req.on('error', reject);
    req.end(body);
  });
}

const isDown = (e) => ['ECONNREFUSED', 'ECONNRESET', 'EHOSTUNREACH', 'ENOTFOUND', 'EPIPE'].includes(e && e.code);
// UE 重启后旧会话失效：可能是 HTTP 404/400，也可能是 200 + JSON-RPC 错误（"Unknown session id ... client should reinitialize"）
const sessionInvalid = (r) => r.status === 404
  || (r.status >= 400 && /session/i.test(r.raw || ''))
  || r.messages.some((m) => m.error && /unknown session|reinitiali[sz]e/i.test(String(m.error.message || '')));

async function initializeUpstream() {
  sessionId = null;
  const params = clientInit || { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'unreal-mcp-bridge', version: '1.0' } };
  const r = await post({ jsonrpc: '2.0', id: `bridge-init-${++internalId}`, method: 'initialize', params });
  const result = r.messages.find((m) => m.result)?.result;
  if (!result) throw new Error(`initialize failed: HTTP ${r.status} ${r.raw.slice(0, 200)}`);
  protocolVersion = result.protocolVersion || protocolVersion;
  await post({ jsonrpc: '2.0', method: 'notifications/initialized' });
  log('session ready', sessionId || '(stateless)');
  return result;
}

async function forward(msg) {
  let r = await post(msg);
  if (sessionInvalid(r)) {
    log('session expired (HTTP', r.status + '), re-initializing');
    await initializeUpstream();
    r = await post(msg);
  }
  return r;
}

function offlineReply(msg, err) {
  if (msg.id === undefined) return; // 通知不需要回复
  if (msg.method === 'initialize') {
    send({ jsonrpc: '2.0', id: msg.id, result: { protocolVersion: msg.params?.protocolVersion || '2025-06-18', capabilities: { tools: { listChanged: true } }, serverInfo: { name: 'unreal-mcp-bridge (editor offline)', version: '1.0' } } });
  } else if (msg.method === 'tools/list') {
    send({ jsonrpc: '2.0', id: msg.id, result: { tools: readCachedTools() } });
  } else if (msg.method === 'ping') {
    send({ jsonrpc: '2.0', id: msg.id, result: {} });
  } else {
    send({ jsonrpc: '2.0', id: msg.id, error: { code: -32000, message: `Unreal Editor 未运行或 MCP 服务未启动（${URL_STR}）。打开编辑器后直接重试即可，无需重启 Claude。(${err.code || err.message})` } });
  }
}

async function handle(msg) {
  if (msg.method === 'initialize') {
    clientInit = msg.params;
    try {
      const result = await initializeUpstream();
      send({ jsonrpc: '2.0', id: msg.id, result: { ...result, capabilities: { ...(result.capabilities || {}), tools: { listChanged: true } } } });
    } catch (e) {
      log('editor offline at initialize:', e.code || e.message);
      offlineReply(msg, e);
    }
    return;
  }
  if (msg.method === 'notifications/initialized') return; // 已在 initializeUpstream 里发过
  try {
    if (!sessionId && msg.method !== 'ping') await initializeUpstream();
    const r = await forward(msg);
    for (const m of r.messages) {
      if (msg.method === 'tools/list' && m.id === msg.id && m.result?.tools) writeCachedTools(m.result.tools);
      send(m);
    }
    if (msg.id !== undefined && !r.messages.some((m) => m.id === msg.id)) {
      send({ jsonrpc: '2.0', id: msg.id, error: { code: -32603, message: `Unreal MCP 返回 HTTP ${r.status}: ${r.raw.slice(0, 300)}` } });
    }
  } catch (e) {
    if (isDown(e) || e.code === 'ETIMEDOUT') { sessionId = null; offlineReply(msg, e); }
    else if (msg.id !== undefined) send({ jsonrpc: '2.0', id: msg.id, error: { code: -32603, message: String(e.message || e) } });
  }
}

const rl = readline.createInterface({ input: process.stdin });
rl.on('line', (line) => {
  if (!line.trim()) return;
  let msg;
  try { msg = JSON.parse(line); } catch { log('bad json from client'); return; }
  queue = queue.then(() => handle(msg)).catch((e) => log('handler error', e.message));
});
rl.on('close', () => process.exit(0));
process.on('uncaughtException', (e) => log('uncaught', e.stack || e.message)); // 绝不因单次异常退出
log('started, target', URL_STR);
