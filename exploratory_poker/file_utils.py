import os
import pathlib
import struct


def load_bytes(bytes_data):
    if isinstance(bytes_data, (str, pathlib.Path)):
        if not os.path.exists(bytes_data):
            raise ValueError(f"File '{bytes_data}' does not exist")
        with open(bytes_data, "rb") as f:
            bytes_data = f.read()
    mv = memoryview(bytes_data)
    return mv


def float_from_bytes(data: bytes, byteorder: str = "little") -> float:
    """Convert 4 bytes to a float32."""
    fmt = '<f' if byteorder == 'little' else '>f'
    return struct.unpack(fmt, data)[0]

    