"""A group's fragment carries its meta and never a hostname (#3668).

`hostname_problems` and `fragment_meta` decide what a box may write before
its fragment is published. What is pinned here is the refusal: a hostname
at any depth is named, a clean fragment passes, and the fragment keys
replace rather than double. Each refusal has a failing case below, so a
check that never fires goes red.
"""

import doctest
import importlib.util
import sys

import pytest

from doppler.tests._repo import repo_root

SCRIPTS = repo_root() / "scripts"


@pytest.fixture(scope="module")
def bench_report():
    """scripts/bench_report.py, by path, removed from sys.modules after."""
    spec = importlib.util.spec_from_file_location(
        "bench_report_fragment_test", SCRIPTS / "bench_report.py"
    )
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    yield mod
    sys.modules.pop("bench_report_fragment_test", None)


def test_doctests_run(bench_report):
    res = doctest.testmod(bench_report, verbose=False)
    assert res.attempted > 0 and res.failed == 0


def test_hostname_under_any_key_at_depth_is_named(bench_report):
    # The failing case: the value is this machine's hostname, under a key
    # nobody named, three levels down. A check that looked only at `node`
    # would pass this document.
    doc = {"benchmarks": [{"extra": {"where": "box-7"}}]}
    assert bench_report.hostname_problems(doc, hostname="box-7") == [
        "$.benchmarks[0].extra.where: names a machine this checkout "
        "knows (begins 'box')"
    ]


def test_hostname_inside_a_longer_string_is_named(bench_report):
    # The failing case for the substring match: a uname line holds the
    # hostname, and equality would let it through.
    doc = {"doppler_meta": {"uname": "Linux box-7 6.18.58 x86_64"}}
    assert bench_report.hostname_problems(doc, hostname="box-7") == [
        "$.doppler_meta.uname: names a machine this checkout knows "
        "(begins 'box')"
    ]


def test_node_key_at_depth_is_refused(bench_report):
    doc = {"doppler_meta": {"nested": {"node": "h"}}}
    assert bench_report.hostname_problems(doc, hostname="zz") == [
        '$.doppler_meta.nested.node: key "node" records a hostname'
    ]


def test_clean_fragment_passes(bench_report):
    doc = {
        "machine_info": {"cpu": {"brand_raw": "AMD"}},
        "doppler_meta": {"group": "box-a", "machine": "box-a"},
    }
    assert bench_report.hostname_problems(doc, hostname="box-7") == []


def test_short_hostname_is_not_matched_by_value(bench_report):
    # A one- or two-character host name would match ordinary strings, so
    # only the key test applies to it.
    assert bench_report.hostname_problems({"x": "a"}, hostname="a") == []


def test_fragment_meta_sets_keys_without_mutating(bench_report):
    base = {"commit": "8a72c5f92", "measured_at": "t"}
    tc = {"compiler": "gcc 16.2.1", "glibc": "2.44"}
    out = bench_report.fragment_meta(base, "box-a", "box-a", "8a72c5f92", tc)
    assert set(bench_report.FRAGMENT_META_KEYS) <= set(out)
    assert out["toolchain"] == tc
    assert "group" not in base, "the input record must not be changed"
    tc["compiler"] = "changed"
    assert out["toolchain"]["compiler"] == "gcc 16.2.1"
