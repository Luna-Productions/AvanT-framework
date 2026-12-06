"""Official Python interface to the AvanT artificial-hardware framework.

The public objects in this package are compiled pybind11 bindings over the
stable AvanT C++ API. AvanT owns discovery, architecture compilation, memory
allocation, kernel execution and reporting; this package does not reimplement
those behaviours in Python.
"""

from . import _avant as _native
from ._avant import *  # noqa: F401,F403

__version__ = _native.__version__
__all__ = [name for name in dir(_native) if not name.startswith("_")]
