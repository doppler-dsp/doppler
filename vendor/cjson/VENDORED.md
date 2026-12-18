# Vendored cJSON

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://github.com/DaveGamble/cJSON
- **Revision:** v1.7.19
- **License:** `MIT`
- **License text:** `vendor/cjson/LICENSE`
- **Built by:** `native/src/wfmcompose/CMakeLists.txt` (module wfmcompose)

## Local changes

- `vendor/cjson/cJSON.c` lines 413-417: NULL guard in the number accessor
- `vendor/cjson/cJSON.c` lines 1606-1610: nesting-depth limit in the printer
- `vendor/cjson/cJSON.c` lines 1789-1793: nesting-depth limit in the printer

## Notes

vendor/cjson/README.md says 'Not yet wired into the build'; wfmcompose compiles it. That README is stale and is regenerated from this entry.
