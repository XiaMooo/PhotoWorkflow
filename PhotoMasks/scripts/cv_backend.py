import ctypes as c
from pathlib import Path
import sys
import numpy as np

p = c.c_void_p
lib = c.CDLL(
    str(
        Path(
            sys._MEIPASS
            if getattr(sys, "frozen", False)
            else Path(__file__).resolve().parents[1]
        )
        / "native/libpm_dnn.so"
    )
)
lib.pm_error.restype = c.c_char_p
lib.pm_open.argtypes = [c.c_char_p]
lib.pm_open.restype = p
lib.pm_run.argtypes = [p, c.c_int, p, p, c.c_char_p, p, c.c_size_t]
lib.pm_close.argtypes = [p]
lib.pm_close.restype = None


class Net:
    def __init__(self, path):
        self.ptr = lib.pm_open(bytes(path))
        if not self.ptr:
            raise RuntimeError(lib.pm_error().decode())

    def __del__(self):
        if getattr(self, "ptr", None):
            lib.pm_close(self.ptr)

    def run(self, x, name, shape):
        x = np.ascontiguousarray(x, dtype="f")
        dims = np.array(x.shape, "i")
        y = np.empty(shape, "f")
        if lib.pm_run(
            self.ptr,
            x.ndim,
            dims.ctypes.data,
            x.ctypes.data,
            name.encode(),
            y.ctypes.data,
            y.size,
        ):
            raise RuntimeError(lib.pm_error().decode())
        return y
