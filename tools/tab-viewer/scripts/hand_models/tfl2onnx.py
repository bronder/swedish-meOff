"""Tiny one-off TFLite -> ONNX converter for the two MediaPipe hand models (no downloads needed).
Writes the ONNX protobuf by hand. Graph is converted to NCHW inside; the model input stays NHWC float [1,H,W,3]."""
import struct, sys, numpy as np
import tfl

# ---- protobuf writer ----
def varint(n):
    n &= (1 << 64) - 1; out = bytearray()
    while True:
        b = n & 0x7F; n >>= 7
        if n: out.append(b | 0x80)
        else: out.append(b); return bytes(out)
def key(f, w): return varint((f << 3) | w)
def f_varint(f, v): return key(f, 0) + varint(v)
def f_bytes(f, b): return key(f, 2) + varint(len(b)) + b
def f_str(f, s): return f_bytes(f, s.encode())
def f_float(f, v): return key(f, 5) + struct.pack('<f', v)

def tensor_proto(name, arr):
    arr = np.ascontiguousarray(arr)
    dt = {np.dtype(np.float32): 1, np.dtype(np.int64): 7, np.dtype(np.int32): 6, np.dtype(np.float16): 10}[arr.dtype]
    b = b''.join(f_varint(1, d) for d in arr.shape) + f_varint(2, dt) + f_str(8, name) + f_bytes(9, arr.tobytes())
    return b

def attr(name, v):
    b = f_str(1, name)
    if isinstance(v, float): return b + f_float(2, v) + f_varint(20, 1)
    if isinstance(v, int): return b + f_varint(3, v) + f_varint(20, 2)
    if isinstance(v, str): return b + f_bytes(4, v.encode()) + f_varint(20, 3)
    if isinstance(v, (list, tuple)): return b + b''.join(f_varint(8, i) for i in v) + f_varint(20, 7)
    raise TypeError(v)

class G:
    def __init__(s): s.nodes = []; s.inits = []; s.n = 0; s.seen = set()
    def node(s, op, ins, outs, **at):
        b = b''.join(f_str(1, i) for i in ins) + b''.join(f_str(2, o) for o in outs) + f_str(3, '%s_%d' % (op, len(s.nodes))) + f_str(4, op)
        b += b''.join(f_bytes(5, attr(k, v)) for k, v in at.items()); s.nodes.append(b)
    def init(s, name, arr):
        # The models' weights are 16-bit numbers already; keep them that way on disk and widen them when the model loads (nothing is lost).
        if name not in s.seen:
            s.seen.add(name)
            if arr.dtype == np.float32 and arr.size > 16 and np.array_equal(arr.astype(np.float16).astype(np.float32), arr):
                s.inits.append(tensor_proto(name + '_h', arr.astype(np.float16))); s.node('Cast', [name + '_h'], [name], to=1)
            else: s.inits.append(tensor_proto(name, arr))
        return name
    def tmp(s, base='t'): s.n += 1; return '%s_%d' % (base, s.n)

def vinfo(name, shape, dt=1):
    dims = b''.join(f_bytes(1, f_varint(1, d)) for d in shape)
    return f_str(1, name) + f_bytes(2, f_bytes(1, f_varint(1, dt) + f_bytes(2, dims)))

def convert(path, out):
    g = tfl.load(path); T = g['tensors']; G_ = G()
    name = lambda i: 't%d' % i
    layout = {}   # tensor idx -> 'nchw' | 'plain'
    ci = g['inputs'][0]; shp = T[ci]['shape']
    in_name = 'input_1'
    G_.node('Transpose', [in_name], [name(ci)], perm=[0, 3, 1, 2]); layout[ci] = 'nchw'
    consts = {}
    def getc(i):
        if i not in consts: consts[i] = tfl.const(g, i)
        return consts[i]
    # DEQUANTIZE: record fp32 constants
    deq = {}
    for o in g['ops']:
        if o['code'] == 'DEQUANTIZE':
            c = getc(o['inputs'][0]); deq[o['outputs'][0]] = c.astype(np.float32)
    def cval(i):
        if i in deq: return deq[i]
        c = getc(i); return None if c is None else (c.astype(np.float32) if c.dtype == np.float16 else c)
    def act(a, x, out):
        if a == 0: return x
        if a == 1: G_.node('Relu', [x], [out]); return out
        if a == 3:
            lo = G_.init(G_.tmp('lo'), np.array(0, np.float32)); hi = G_.init(G_.tmp('hi'), np.array(6, np.float32)); G_.node('Clip', [x, lo, hi], [out]); return out
        raise ValueError('act %d' % a)
    def tens(i):
        return name(i)
    for o in g['ops']:
        c, ins, outs, op = o['code'], o['inputs'], o['outputs'], o['opt']
        if c == 'DEQUANTIZE': continue
        def ensure_data(i):
            """name of a tensor input; constants become initializers."""
            v = cval(i)
            if v is not None and i not in layout:
                return G_.init('c%d' % i, v)
            return name(i)
        if c in ('CONV_2D', 'DEPTHWISE_CONV_2D'):
            w = cval(ins[1]); b = cval(ins[2]) if len(ins) > 2 and ins[2] >= 0 else None
            if c == 'CONV_2D':
                pad, sw, sh, a, dw, dh = op.i8(0), op.i32(1), op.i32(2), op.i8(3), op.i32(4, 1), op.i32(5, 1)
                wn = np.ascontiguousarray(w.transpose(0, 3, 1, 2)); group = 1
            else:
                pad, sw, sh, mult, a, dw, dh = op.i8(0), op.i32(1), op.i32(2), op.i32(3), op.i8(4), op.i32(5, 1), op.i32(6, 1)
                wn = np.ascontiguousarray(w.transpose(3, 0, 1, 2)); group = wn.shape[0] // mult
            wi = G_.init('w%d' % ins[1], wn); bi = G_.init('b%d' % ins[2], b.astype(np.float32)) if b is not None else None
            tmpn = G_.tmp('cv') if a else name(outs[0])
            at = dict(strides=[sh, sw], dilations=[dh, dw], group=group, kernel_shape=[wn.shape[2], wn.shape[3]], auto_pad='SAME_UPPER' if pad == 0 else 'VALID')
            G_.node('Conv', [name(ins[0]), wi] + ([bi] if bi else []), [tmpn], **at)
            if a: act(a, tmpn, name(outs[0]))
            layout[outs[0]] = 'nchw'
        elif c == 'PRELU':
            al = cval(ins[1]).reshape(-1, 1, 1).astype(np.float32); G_.node('PRelu', [name(ins[0]), G_.init('a%d' % ins[1], al)], [name(outs[0])]); layout[outs[0]] = layout.get(ins[0], 'nchw')
        elif c == 'ADD':
            a = op.i8(0) if op else 0; tmpn = G_.tmp('ad') if a else name(outs[0])
            G_.node('Add', [ensure_data(ins[0]), ensure_data(ins[1])], [tmpn])
            if a: act(a, tmpn, name(outs[0]))
            layout[outs[0]] = layout.get(ins[0], layout.get(ins[1], 'nchw'))
        elif c == 'MAX_POOL_2D':
            pad, sw, sh, fw, fh = op.i8(0), op.i32(1), op.i32(2), op.i32(3), op.i32(4)
            G_.node('MaxPool', [name(ins[0])], [name(outs[0])], kernel_shape=[fh, fw], strides=[sh, sw], auto_pad='SAME_UPPER' if pad == 0 else 'VALID'); layout[outs[0]] = 'nchw'
        elif c == 'PAD':
            p = cval(ins[1]).astype(np.int64)
            pads = np.array([p[0][0], p[3][0], p[1][0], p[2][0], p[0][1], p[3][1], p[1][1], p[2][1]], np.int64)
            G_.node('Pad', [name(ins[0]), G_.init('p%d' % ins[1], pads)], [name(outs[0])], mode='constant'); layout[outs[0]] = 'nchw'
        elif c == 'RESIZE_BILINEAR':
            oh, ow = T[outs[0]]['shape'][1:3]; ch = T[outs[0]]['shape'][3]
            ac, hp = op.bool(2), op.bool(3)
            mode = 'align_corners' if ac else ('half_pixel' if hp else 'asymmetric')
            sizes = G_.init('sz%d' % outs[0], np.array([1, ch, oh, ow], np.int64)); e1 = G_.init('e1_%d' % outs[0], np.array([], np.float32)); e2 = G_.init('e2_%d' % outs[0], np.array([], np.float32))
            G_.node('Resize', [name(ins[0]), e1, e2, sizes], [name(outs[0])], mode='linear', coordinate_transformation_mode=mode); layout[outs[0]] = 'nchw'
        elif c == 'CONCATENATION':
            ax = op.i32(0); a = op.i8(1)
            lay = layout.get(ins[0], 'plain')
            if lay == 'nchw' and len(T[ins[0]]['shape']) == 4: ax = {0: 0, 1: 2, 2: 3, 3: 1}[ax if ax >= 0 else ax + 4]
            elif ax < 0: ax += len(T[ins[0]]['shape'])
            G_.node('Concat', [name(i) for i in ins], [name(outs[0])], axis=ax); layout[outs[0]] = lay
            assert a == 0
        elif c == 'RESHAPE':
            x = name(ins[0])
            if layout.get(ins[0]) == 'nchw' and len(T[ins[0]]['shape']) == 4:
                xt = G_.tmp('tp'); G_.node('Transpose', [x], [xt], perm=[0, 2, 3, 1]); x = xt
            ns = G_.init('rs%d' % outs[0], np.array(T[outs[0]]['shape'], np.int64))
            G_.node('Reshape', [x, ns], [name(outs[0])]); layout[outs[0]] = 'plain'
            if len(T[outs[0]]['shape']) == 4: raise ValueError('4D reshape output unsupported')
        elif c == 'LOGISTIC':
            G_.node('Sigmoid', [name(ins[0])], [name(outs[0])]); layout[outs[0]] = layout.get(ins[0], 'plain')
        elif c == 'MEAN':
            ax = cval(ins[1]).ravel().tolist(); kd = op.bool(0)
            ax = [{0: 0, 1: 2, 2: 3, 3: 1}[a] for a in ax]
            G_.node('ReduceMean', [name(ins[0])], [name(outs[0])], axes=ax, keepdims=1 if kd else 0); layout[outs[0]] = 'nchw' if kd else 'plain'
        elif c == 'FULLY_CONNECTED':
            w = cval(ins[1]); b = cval(ins[2]) if len(ins) > 2 and ins[2] >= 0 else None; a = op.i8(0)
            x = name(ins[0])
            if layout.get(ins[0]) == 'nchw':
                xt = G_.tmp('fl'); G_.node('Flatten', [x], [xt], axis=1); x = xt     # 1x1 spatial after mean -> same order
            tmpn = G_.tmp('fc') if a else name(outs[0])
            G_.node('Gemm', [x, G_.init('w%d' % ins[1], w.astype(np.float32))] + ([G_.init('b%d' % ins[2], b.astype(np.float32))] if b is not None else []), [tmpn], transB=1)
            if a: act(a, tmpn, name(outs[0]))
            layout[outs[0]] = 'plain'
        else:
            raise ValueError('unsupported op ' + c)
    outs = g['outputs']
    graph = b''.join(f_bytes(1, n) for n in G_.nodes) + f_str(2, 'hand') + b''.join(f_bytes(5, i) for i in G_.inits)
    graph += f_bytes(11, vinfo(in_name, T[ci]['shape'])) + b''.join(f_bytes(12, vinfo(name(i), T[i]['shape'])) for i in outs)
    model = f_varint(1, 8) + f_bytes(8, f_str(1, '') + f_varint(2, 13)) + f_bytes(7, graph) + f_str(2, 'tflite2onnx-mini')
    open(out, 'wb').write(model)
    print('wrote', out, len(model), 'bytes; outputs', [name(i) + str(T[i]['shape']) for i in outs])
    return [name(i) for i in outs]

if __name__ == '__main__':
    convert(sys.argv[1], sys.argv[2])

