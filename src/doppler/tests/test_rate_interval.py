"""One record, one name, in every module that returns it (doppler#4236)."""

import importlib
import pkgutil

import doppler

FIELDS = ("p_hat", "lo", "hi", "rel", "conf", "errors", "symbols")


def _records():
    """``(module, class name)`` of each public class with those fields."""
    for info in pkgutil.iter_modules(doppler.__path__):
        if not info.ispkg or info.name in ("tests", "examples"):
            continue
        module = importlib.import_module(f"doppler.{info.name}")
        for obj in vars(module).values():
            if (
                isinstance(obj, type)
                and getattr(obj, "n_fields", 0) == len(FIELDS)
                and all(hasattr(obj, f) for f in FIELDS)
            ):
                yield info.name, obj.__name__


def test_the_interval_has_one_name_in_every_module():
    found = sorted(_records())
    assert found == [(m, "RateInterval") for m in ("ber", "dsss", "wfm")]
