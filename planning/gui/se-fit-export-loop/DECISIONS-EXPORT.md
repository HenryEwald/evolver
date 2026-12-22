# SE-FIT-EXPORT decisions (D-EXP-n)

Distinct id prefix so these never clash with Codex's D-nnn entries.

- D-EXP-1 (s1/s2): pure E1 core in `gui/export/stlexport.{h,cpp}`; exact engine
  decimals from element pages, never the display snapshot. Details: LEDGER.md "Decisions".
- D-EXP-2 (s1/s3): live paging through a Shell hook (`exportStateChanged`,
  `exportQueryInFlight`); Export STL tab in the Results dock rebuilt from a
  persistent `StlExportController`. Details: LEDGER.md "Decisions".
- D-EXP-3 (s5, 2026-12-22): a retained (saved) mesh is read by a disposable,
  sandboxed `Mcp::HeadlessWorkspace` running the live engine's executable in a
  temporary scratch folder, never by the live engine. Its identity is the file's
  SHA-256 (taken before loading, rechecked after the read and on every Save).
  Reason: a content digest detects any edit and survives copying, and a separate
  engine keeps the live document, revision and history untouched (plan E1;
  the same isolation E4 needs). Alternative rejected: loading the file into the
  live engine (changes the user's document) or parsing .dmp in C++ (a second
  datafile parser; the engine is the authority).
