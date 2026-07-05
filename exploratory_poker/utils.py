import numpy as np
import scipy.sparse as sp


def hand_id_unordered(c0: int, c1: int) -> int:
    """Map an unordered 2-card combo (0<=a<b<52) to [0, 1325] via triangular indexing."""
    a, b = (c0, c1) if c0 < c1 else (c1, c0)
    return a + b * (b - 1) // 2


def decode_hand_key(key) -> tuple[int, int]:
    """
    Normalize various key encodings to a 2-tuple of card ids (unordered):
      - tuple/list: (a, b)
      - string: "a,b"
      - int (packed): a + 52 * b
    """
    if isinstance(key, (tuple, list)) and len(key) == 2:
        a, b = int(key[0]), int(key[1])
    elif isinstance(key, str):
        if "," in key:
            sa, sb = key.split(",", 1)
            a, b = int(sa), int(sb)
        else:
            packed = int(key)
            a, b = int(packed % 52), int(packed // 52)
    elif isinstance(key, (np.integer, int)):
        packed = int(key)
        a, b = int(packed % 52), int(packed // 52)
    else:
        raise ValueError(f"Unsupported hand key format: {type(key)} {key}")

    # Canonicalize unordered pair
    if a == b:
        raise ValueError("Invalid starting hand with duplicate card ids")
    return (a, b) if a < b else (b, a)


def dict_to_csr_components(start_hand_rank_freq: dict, n_cols: int, dtype=np.int32):
    """
    Build CSR components (indptr, indices, data, shape) for shape (1326, n_cols).
    Counts are stored as dtype (default int32).
    """
    n_rows = 1326
    row_bins = [[] for _ in range(n_rows)]  # per-row list of (col, val)

    for hk, counter in start_hand_rank_freq.items():
        a, b = decode_hand_key(hk)
        r = hand_id_unordered(a, b)

        # Counter may have string keys when loaded from json
        for col_str, cnt in dict(counter).items():
            c = int(col_str)
            v = int(cnt)
            if v == 0:
                continue
            if not (0 <= c < n_cols):
                # If caller passed n_cols=len(val_to_ordinal), ordinals must be 0..n_cols-1
                raise ValueError(f"Column index {c} out of range [0, {n_cols})")
            row_bins[r].append((c, v))

    # Build CSR from per-row bins
    indptr = np.zeros(n_rows + 1, dtype=np.int64)
    # First compute counts per row
    for i in range(n_rows):
        indptr[i + 1] = indptr[i] + len(row_bins[i])

    nnz = int(indptr[-1])
    indices = np.empty(nnz, dtype=np.int32)
    data = np.empty(nnz, dtype=dtype)

    # Fill in sorted by column within each row for better locality
    offset = 0
    for i in range(n_rows):
        if not row_bins[i]:
            continue
        row_bins[i].sort(key=lambda t: t[0])
        k = len(row_bins[i])
        indices[offset:offset + k] = [t[0] for t in row_bins[i]]
        data[offset:offset + k] = [t[1] for t in row_bins[i]]
        offset += k

    shape = (n_rows, int(n_cols))
    return indptr.astype(np.int64), indices, data, shape


def dict_to_sparse_matrix(start_hand_rank_freq: dict, n_cols: int, dtype=np.int32):
    """
    Return a SciPy csr_matrix if SciPy is available; otherwise return CSR components dict.
    """
    indptr, indices, data, shape = dict_to_csr_components(start_hand_rank_freq, n_cols, dtype=dtype)
    return sp.csr_matrix((data, indices, indptr), shape=shape, dtype=dtype)
    

def save_sparse(path: str, sparse_obj, compressed: bool = True):
    """
    Save sparse matrix in a compact NPZ:
      - If SciPy csr_matrix: use scipy.sparse.save_npz(compressed=True).
      - Else: save CSR components (indptr, indices, data, shape, dtype) via np.savez_compressed.
    """
    sp.save_npz(path, sparse_obj.tocsr(), compressed=compressed)


def load_sparse(path: str):
    """
    Load the saved sparse matrix:
      - If SciPy available and file is scipy-format npz: returns csr_matrix.
      - Else returns components dict (indptr, indices, data, shape, dtype).
    """
    return sp.load_npz(path)

# --- Flop id (base-52 encoding on sorted cards a<b<c) ---

def flop_id_sorted(c0: int, c1: int, c2: int) -> int:
    a, b, c = sorted((int(c0), int(c1), int(c2)))
    return a + 52 * b + 52 * 52 * c  # base-52 encoding

def flop_id_decode(fid: int) -> tuple[int, int, int]:
    c = fid // (52 * 52)
    rem = fid % (52 * 52)
    b = rem // 52
    a = rem % 52
    return (a, b, c)

# --- combinatorial tables for compact flop ids ---
COMB2 = np.array([n*(n-1)//2 for n in range(53)], dtype=np.int64)   # C(n,2)
COMB3 = np.array([n*(n-1)*(n-2)//6 for n in range(53)], dtype=np.int64)  # C(n,3)
CNK_F_DIM = int(COMB3[52])  # 22100

def flop_id_cnk(c0: int, c1: int, c2: int) -> int:
    """Rank sorted flop (a<b<c) into [0, C(52,3)). id = C(c,3) + C(b,2) + a."""
    a, b, c = sorted((int(c0), int(c1), int(c2)))
    if not (0 <= a < b < c < 52):
        raise ValueError(f"Invalid flop cards: {(c0, c1, c2)}")
    return int(COMB3[c] + COMB2[b] + a)

def flop_id_cnk_decode(fid: int) -> tuple[int, int, int]:
    """Inverse of flop_id_cnk. Returns (a,b,c) with 0<=a<b<c<52."""
    r = int(fid)
    if not (0 <= r < CNK_F_DIM):
        raise ValueError(f"Flop id out of range: {fid}")
    c = int(np.searchsorted(COMB3, r, side="right") - 1)
    r -= int(COMB3[c])
    b = int(np.searchsorted(COMB2[:c+1], r, side="right") - 1)
    a = int(r - COMB2[b])
    return a, b, c

class Coo3Builder:
    """
    Build a 3D sparse tensor in COO form for shape (F, H=1326, O):
      - f: flop ids (dtype f_dtype)
      - h: hand ids 0..1325 (uint16)
      - o: ordinals 0..n_cols-1 (uint16)
      - v: counts (dtype)
    """
    def __init__(self, n_flop_dim: int, n_cols: int, n_hands: int = 1326,
                 dtype=np.int32, f_dtype=np.uint16):
        self.n_flop_dim = int(n_flop_dim)
        self.n_cols = int(n_cols)
        self.n_hands = int(n_hands)
        self.dtype = np.dtype(dtype)
        self.f_dtype = np.dtype(f_dtype)
        self._f = []
        self._h = []
        self._o = []
        self._v = []

    def add_row(self, flop_id: int, hand_id: int, cols: np.ndarray, vals: np.ndarray):
        if cols.size == 0:
            return
        self._f.append(np.full(cols.size, flop_id, dtype=self.f_dtype))
        self._h.append(np.full(cols.size, hand_id, dtype=np.uint16))
        self._o.append(cols.astype(np.uint16, copy=False))
        self._v.append(vals.astype(self.dtype, copy=False))

    def finalize(self):
        if not self._o:
            f = np.empty(0, dtype=self.f_dtype)
            h = np.empty(0, dtype=np.uint16)
            o = np.empty(0, dtype=np.uint16)
            v = np.empty(0, dtype=self.dtype)
        else:
            f = np.concatenate(self._f)
            h = np.concatenate(self._h)
            o = np.concatenate(self._o)
            v = np.concatenate(self._v)
        shape = (self.n_flop_dim, self.n_hands, self.n_cols)
        return f, h, o, v, shape

    def save_npz(self, path: str, compressed: bool = True):
        f, h, o, v, shape = self.finalize()
        saver = np.savez_compressed if compressed else np.savez
        saver(
            path,
            f=f, h=h, o=o, v=v,
            shape=np.array(shape, dtype=np.int64),
            meta=np.array(
                {"encoding": "flop_cnk", "f_dtype": self.f_dtype.name, "v_dtype": self.dtype.name},
                dtype=object,
            ),
        )