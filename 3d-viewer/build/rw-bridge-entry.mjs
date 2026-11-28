// Bridge entry: exposes rw-parser (GPL-3.0, by Timic3 — https://github.com/Timic3/rw-parser)
// as a browser global, with a Buffer polyfill since rw-parser's ByteStream expects a Node Buffer.
import { Buffer } from 'buffer';
import { DffParser, TxdParser } from 'rw-parser';

window.Buffer = Buffer;
window.RWParser = { DffParser, TxdParser };
