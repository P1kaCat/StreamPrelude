# Contributing

Thanks for helping! Please:

1. Open an issue first for large changes.
2. Keep the layering (see `docs/ARCHITECTURE.md`): business logic goes in the
   pure core with unit tests; OBS/Qt code stays in `src/obs`, `src/rendering`,
   `src/media/media_layer.*`, `src/ui`.
3. Never call a libobs/frontend function without checking it exists in the
   minimum supported OBS headers (31.0).
4. No user-visible string in code: add a key to **both** `data/locale/en-US.ini`
   and `data/locale/fr-FR.ini`.
5. Run the unit tests (`docs/DEVELOPER.md`) and format with the repository's
   `.clang-format`.
6. Describe how you tested (unit tests, real OBS version, platform). Never
   report a test as passing if it was not run.

By contributing you agree that your contributions are licensed under
GPL-2.0-or-later.
