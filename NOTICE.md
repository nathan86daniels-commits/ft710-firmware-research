# Parts that are not ours

| What | Where | Terms |
|---|---|---|
| `decode_sfl.py` from [Nikolay-Kha/ft710-internals](https://github.com/Nikolay-Kha/ft710-internals) | `tools/decode_sfl.py` | Unlicense (public domain) |
| Michroma, Barlow Semi Condensed | `fonts/`, `web/*.woff`, and shapes generated from them in `src/` and `web/patch_data.js` | SIL Open Font License 1.1, see `fonts/OFL.txt` |
| Screenshots of the FT-710's display | `web/*.png` | They show Yaesu's interface alongside our changes, for identification |

Yaesu's firmware is not included. `web/patch_data.js` holds only bytes where our build differs from Yaesu's file, and
`src/display/gen_patch.py` refuses to write it if a run of 32 or more of those bytes also appears in Yaesu's firmware. The one exception is generated
sprite position tables, which can match by coincidence.

The documentation quotes a few individual instructions and addresses where they are needed to explain a change.
