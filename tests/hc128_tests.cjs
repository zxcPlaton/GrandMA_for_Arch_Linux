'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {hc128xor, decodeStartup} = require('../tools/decode-onpc-startup.cjs');
const hex = s => Buffer.from(s.replace(/\s/g, ''), 'hex');
// Independent eSTREAM hc-128.c reference vectors, as published at:
// https://raw.githubusercontent.com/weidai11/cryptopp/master/TestVectors/hc128.txt
// Retrieved for this experiment; these contain no MA/vendor material.
const vectors = [
  ['one byte', '2923be84e16cd6ae529049f1f1bbe9eb', 'b3a6db3c870c3e99245e0d1c06b747de', 'b3', '1f'],
  ['four bytes', '1fdab0ca9902b9729d492c807ec599d5', 'e980b2eac9cc53bf67d6bf14d67e2ddc', '8e6683ef', '60f109d3'],
  ['sixteen bytes', 'ca6fd5cfd3a195ce5abe65272af607ad', 'a1be65a6b4c9c0693234092c4d018f17', '56c6db9dc8a6d80b888138616b681262', '9e450e2055249807a66a569666c30c8d'],
  ['sixty-four bytes', 'b5683c2995679e23853b72f469cb55d8', '5e4bf6ca42b3c3997670c23ee259bc6d',
    '3ae4a16a809a281ecbc8b66a467881bb7b9ff5dfd298571754d1a86db5c5cc47922aeb3df76b18282458307b911d05d72f70bcd9f10f74378b6a290b7a9cd76e',
    'd113b9739f49c0d4e4f2ebcdfa50fc8c120915d3a8d281bf8db2d84cde0e135db519ec5731714db2677569ffa0ea23d1b1c067662dc1beb5fecef91cbe94752b'],
  ['sixty-five bytes', '44a0e24901c2b5681a53a9d051a12953', '01271561a7006321a2a20cc037c8260a',
    'd8b04d37a68748073422ea118eee35577a2ac61ffd536dfe21e01b36f6300142d7c1f6aeeea2192cfb2bb8e550eb710d20e297bafaf0d8f6918e1c12bebcaf3ec8',
    '00a66964d05879645d1f6e05a201bc1fd6d9dc2ad519cd17050474f3786d856fef2492792d700d7b1f3a3dff30c5c9878aa2e8040aac1d46773a95c22c67cb0968'],
];
for (const [label, key, iv, plain, cipher] of vectors) {
  test('HC-128 reference: ' + label, () => {
    assert.deepEqual(hc128xor(hex(plain), hex(key), hex(iv)), hex(cipher));
    assert.deepEqual(hc128xor(hex(cipher), hex(key), hex(iv)), hex(plain));
  });
}
test('Empty data and strict key/IV/input validation', () => {
  assert.deepEqual(hc128xor(Buffer.alloc(0), Buffer.alloc(16), Buffer.alloc(16)), Buffer.alloc(0));
  assert.throws(() => hc128xor(Buffer.alloc(1), Buffer.alloc(15), Buffer.alloc(16)), RangeError);
  assert.throws(() => hc128xor(Buffer.alloc(1), Buffer.alloc(16), Buffer.alloc(17)), RangeError);
  assert.throws(() => hc128xor([], Buffer.alloc(16), Buffer.alloc(16)), TypeError);
});
test('Round trip across multiple P/Q counter cycles and partial final words', () => {
  const key = Buffer.from('00112233445566778899aabbccddeeff', 'hex');
  const iv = Buffer.from('ffeeddccbbaa99887766554433221100', 'hex');
  const plain = Buffer.from(Array.from({length:8193}, (_,i) => (i*37+11)&255));
  const saved = Buffer.from(plain), encrypted = hc128xor(plain, key, iv);
  assert.deepEqual(plain, saved);
  assert.notDeepEqual(encrypted, plain);
  assert.deepEqual(hc128xor(encrypted, key, iv), plain);
});
test('Startup analysis refuses an unknown executable before any decode/output', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'gma2-startup-negative-'));
  try {
    const input = path.join(dir, 'not-original.bin');
    fs.writeFileSync(input, Buffer.from('not an executable'));
    assert.throws(() => decodeStartup(input), /Unsupported executable/);
    assert.deepEqual(fs.readdirSync(dir), ['not-original.bin']);
  } finally { fs.rmSync(dir, {recursive:true, force:true}); }
});
