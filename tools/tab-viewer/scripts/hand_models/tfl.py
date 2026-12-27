"""Minimal TFLite flatbuffer reader (no schema package needed)."""
import struct, numpy as np

class Tab:
    def __init__(s, b, pos): s.b, s.pos = b, pos
    def _off(s, f):
        vt = s.pos - struct.unpack_from('<i', s.b, s.pos)[0]
        vs = struct.unpack_from('<H', s.b, vt)[0]
        o = 4 + 2 * f
        if o >= vs: return 0
        return struct.unpack_from('<H', s.b, vt + o)[0]
    def has(s, f): return s._off(f) != 0
    def i32(s, f, d=0):
        o = s._off(f); return struct.unpack_from('<i', s.b, s.pos + o)[0] if o else d
    def u32(s, f, d=0):
        o = s._off(f); return struct.unpack_from('<I', s.b, s.pos + o)[0] if o else d
    def i8(s, f, d=0):
        o = s._off(f); return struct.unpack_from('<b', s.b, s.pos + o)[0] if o else d
    def u8(s, f, d=0):
        o = s._off(f); return struct.unpack_from('<B', s.b, s.pos + o)[0] if o else d
    def f32(s, f, d=0.0):
        o = s._off(f); return struct.unpack_from('<f', s.b, s.pos + o)[0] if o else d
    def bool(s, f, d=False):
        o = s._off(f); return bool(s.b[s.pos + o]) if o else d
    def _vec(s, f):
        o = s._off(f)
        if not o: return None, 0
        p = s.pos + o; p += struct.unpack_from('<I', s.b, p)[0]
        return p + 4, struct.unpack_from('<I', s.b, p)[0]
    def vec_i32(s, f):
        p, n = s._vec(f); return list(struct.unpack_from('<%di' % n, s.b, p)) if n else []
    def vec_u8(s, f):
        p, n = s._vec(f); return bytes(s.b[p:p + n]) if n else b''
    def vec_tab(s, f):
        p, n = s._vec(f); out = []
        for i in range(n):
            q = p + 4 * i; out.append(Tab(s.b, q + struct.unpack_from('<I', s.b, q)[0]))
        return out
    def tab(s, f):
        o = s._off(f)
        if not o: return None
        q = s.pos + o; return Tab(s.b, q + struct.unpack_from('<I', s.b, q)[0])
    def string(s, f):
        o = s._off(f)
        if not o: return ''
        q = s.pos + o; q += struct.unpack_from('<I', s.b, q)[0]
        n = struct.unpack_from('<I', s.b, q)[0]; return bytes(s.b[q + 4:q + 4 + n]).decode()

def root(b):
    return Tab(b, struct.unpack_from('<I', b, 0)[0])

BUILTIN = {0: 'ADD', 1: 'AVERAGE_POOL_2D', 2: 'CONCATENATION', 3: 'CONV_2D', 4: 'DEPTHWISE_CONV_2D', 6: 'DEQUANTIZE', 9: 'FULLY_CONNECTED',
           14: 'LOGISTIC', 17: 'MAX_POOL_2D', 18: 'MUL', 19: 'RELU', 22: 'RESHAPE', 23: 'RESIZE_BILINEAR', 25: 'SOFTMAX', 34: 'PAD', 36: 'GATHER',
           39: 'TRANSPOSE', 40: 'MEAN', 41: 'SUB', 42: 'DIV', 43: 'SQUEEZE', 45: 'STRIDED_SLICE', 47: 'EXP', 49: 'SPLIT', 53: 'CAST', 54: 'PRELU',
           55: 'MAXIMUM', 56: 'ARG_MAX', 57: 'MINIMUM', 59: 'NEG', 60: 'PADV2', 65: 'SLICE', 70: 'EXPAND_DIMS', 74: 'SUM', 83: 'PACK',
           117: 'HARD_SWISH'}
TTYPE = {0: np.float32, 1: np.float16, 2: np.int32, 3: np.uint8, 4: np.int64, 6: np.bool_, 7: np.int16, 9: np.int8}

def load(path):
    b = open(path, 'rb').read(); m = root(b)
    codes = []
    for oc in m.vec_tab(1):
        dep = oc.i8(0); bc = oc.i32(3, 0)
        codes.append(max(dep, bc))
    bufs = [t.vec_u8(0) for t in m.vec_tab(4)]
    sg = m.vec_tab(2)[0]
    tensors = []
    for t in sg.vec_tab(0):
        tensors.append(dict(shape=t.vec_i32(0), type=t.u8(1), buffer=t.u32(2), name=t.string(3)))
    ops = []
    for o in sg.vec_tab(3):
        ops.append(dict(code=BUILTIN.get(codes[o.u32(0)], 'OP%d' % codes[o.u32(0)]), inputs=o.vec_i32(1), outputs=o.vec_i32(2), opt=o.tab(4), opt_type=o.u8(3)))
    return dict(tensors=tensors, ops=ops, bufs=bufs, inputs=sg.vec_i32(1), outputs=sg.vec_i32(2))

def const(g, i):
    t = g['tensors'][i]; raw = g['bufs'][t['buffer']]
    if not raw: return None
    return np.frombuffer(raw, TTYPE[t['type']]).reshape(t['shape'] or [1]).copy()

if __name__ == '__main__':
    import sys, collections
    g = load(sys.argv[1]); print('inputs', [(g['tensors'][i]['name'], g['tensors'][i]['shape']) for i in g['inputs']])
    print('outputs', [(g['tensors'][i]['name'], g['tensors'][i]['shape']) for i in g['outputs']])
    print(collections.Counter(o['code'] for o in g['ops']))
