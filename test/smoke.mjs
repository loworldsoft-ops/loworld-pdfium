// 빌드 결과를 Node 에서 띄워 확장 함수가 들어 있고 동작하는지 본다.
// 사용: node test/smoke.mjs <dist 폴더>
import { pathToFileURL } from 'node:url';
import { join, resolve } from 'node:path';
import assert from 'node:assert/strict';

const dist = resolve(process.argv[2] ?? 'dist');
const { default: createEngine } = await import(pathToFileURL(join(dist, 'engine.mjs')).href);
const m = await createEngine();
const call = (name, ret, args = [], vals = []) => m.ccall(name, ret, args, vals);

call('FPDF_InitLibrary', null);
assert.equal(call('PXE_GetApiVersion', 'number'), 1);
const info = JSON.parse(m.UTF8ToString(call('PXE_GetBuildInfo', 'number')));
assert.ok(info.pdfium, 'build info 에 pdfium 리비전이 있어야 한다');

const doc = call('FPDF_CreateNewDocument', 'number');
assert.ok(doc);
const page = call('FPDFPage_New', 'number', ['number', 'number', 'number', 'number'], [doc, 0, 595, 842]);
assert.ok(page);
assert.equal(call('FPDF_GetPageCount', 'number', ['number'], [doc]), 1);
assert.equal(call('PXEDoc_SetLang', 'number', ['number', 'string'], [doc, 'ko-KR']), 1);
assert.equal(call('PXEDoc_SetLang', 'number', ['number', 'string'], [0, 'ko-KR']), 0);
call('FPDF_ClosePage', null, ['number'], [page]);
call('FPDF_CloseDocument', null, ['number'], [doc]);
call('FPDF_DestroyLibrary', null);
console.log('smoke ok', info);
