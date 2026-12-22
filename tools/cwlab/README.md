The CW decoder on its own.

- `core.c`: the decoder. Tables and settings are filled in where the `/*TABLES*/`, `/*PARAMS*/` and `/*MORSE*/` marks are. The finished version is in `src/display/cw_sa.c`.
- `params.json`: the settings found by tuning.
- `gen_tab.py`: makes the filter tables from those settings.
- `score.py`: compares decoded text with the right answers.

The test recordings are not included, so `score.py` needs an `index.json` and clips of your own. See [the write-up](../../docs/audio-and-cw.md).
