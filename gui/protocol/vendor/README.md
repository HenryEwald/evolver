# cJSON encoding dependency

Pinned upstream [cJSON v1.7.19](https://github.com/DaveGamble/cJSON/releases/tag/v1.7.19).
`cJSON.c`, `cJSON.h` and `LICENSE` were downloaded from that tag's raw GitHub
files without edits. [MIT license](LICENSE) is retained for distribution.

SHA-256 (raw upstream bytes):

| File | SHA-256 |
| --- | --- |
| cJSON.c | 298581a04a36c0165da4b0aade235c23088cb2faa58651d720ea2f3706ed0b0d |
| cJSON.h | 25b0145150d500498e4d209cec69c18c42cf818bffcc54690be3b895a2a16dee |
| LICENSE | a36dda207c36db5818729c54e7ad4e8b0c6fba847491ba64f372c1a2037b6d5c |

Build sets `CJSON_NESTING_LIMIT=16`. The protocol wrapper adds Unicode, strict
syntax, duplicate-key, resource, envelope and field-shape validation. Do not
regenerate or reformat upstream files. Review dependency updates against the
adversarial gate and update these hashes together.
