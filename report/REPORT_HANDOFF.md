# Report handoff: Assignment 4 (5G NR in ns-3), LaTeX report

State on 2026-11-28: **the draft is complete** (10 pages including references, page 10 half used).
This file tells a new chat how the report is built so it can make changes safely.
Background on the project itself: `../PROJECT_NOTES.md` (sections 9, 7b, 7c, 7d).

---

## 1. Prompt to start a new chat

Copy this into the new chat and add the changes you want at the end:

```
Read scratch/mobile_project/report/REPORT_HANDOFF.md first, then
scratch/mobile_project/PROJECT_NOTES.md (sections 9, 7b, 7c, 7d) for the facts.
The Assignment 4 report (LaTeX, IEEEtran, in scratch/mobile_project/report/) is finished.
I want to change some details. Rules: formal technical English, use only facts from
PROJECT_NOTES.md, keep the report at 10 pages maximum, don't rerun simulations or plots,
compile with latexmk after each change and show me the PDF.
Changes I want:
1. ...
```

---

## 2. Files

| File | Content | Sources in PROJECT_NOTES.md |
|---|---|---|
| `main.tex` | Preamble, macros, title, `\author`, `\markboth`, list of sections | - |
| `sections/introduction.tex` | Unnumbered introduction | assignment objective |
| `sections/scenario.tex` | I. Scenario: RAN, core and IP, NSA note, mobility, traffic, Table I (CLI options) | 2, 3, 7d |
| `sections/configuration.tex` | II. NR config (Tables II BWPs, III radio), QoS flows (Table IV, Eq. 1 QoS weight), runs and outputs (Table V) | 2, 3, 4, 5 |
| `sections/results.tex` | III-A saturation (Table VI, Fig. 2), III-B PCAP (Fig. 3), III-C REM (Fig. 4), III-D moving UE (Fig. 5), III-E delay over time (Fig. 6), III-F layers (Table VII), III-G control messages (Table VIII), III-H random access (Table IX) | 5, 6 (findings 1-16), 6b |
| `sections/issues.tex` | IV. Five issues, bold run-in paragraphs | 3, 4, 7, finding 15 |
| `sections/recommendations.tex` | V. Eight numbered recommendations, each pointing to its results subsection | 7c |
| `sections/conclusion.tex` | VI. Summary only, no new facts | - |
| `figures/topology.tex` | Fig. 1, TikZ drawing of the topology (radio part to scale, core logical) | 2 |
| `figures/*.png` | Copies of `runs/graphs/*.png` and the Wireshark screenshots from `results/` (`TCP_handshake&Web_download.png` renamed `TCP_handshake_web_download.png`) | - |
| `references.bib` | ns-3, course lectures L04/L05/L06 (Hosek, Masek; MPA-KPM 26/27Z). 3GPP specs removed on 2026-11-28 at the user's request | - |
| `IEEEtran.cls`, `IEEEtran.bst` | Official class and style from CTAN (V1.8b); not installed in the local TeX Live | - |
| `.latexmkrc` | pdflatex, aux files in `build/`, PDF = `main.pdf` | - |

Figures 2-5 use only part of the original PNG, selected with `\includegraphics[trim=..., clip]`
(the PNGs themselves are untouched):
- Fig. 2: voice UE1->UE0 panel and web downlink panel of `4_latency_distribution.png`
- Fig. 3: packet lists of the two Wireshark screenshots (menus and right end cut)
- Fig. 4: BWP0 row of `8_rem_all_bwps.png` (BWP1/2 practically identical)
- Fig. 5: `6_ue6_signal_sinr.png` without its main title
- Fig. 6: `7_delay_over_time_all.png`, whole image at column width

Unused copies in `figures/`: graphs 1, 2, 3, 5, `7_delay_over_time_per_ue.png`, `netanim_topology.png`,
`UDP_conversation.png`, `TCP_conversation.png`, `summary.csv`.

---

## 3. Build and check

```bash
cd ~/ns-3-dev/scratch/mobile_project/report
latexmk                      # builds main.pdf (twice + BibTeX as needed)
grep -n "^!\|Overfull\|undefined" build/main.log    # should print nothing
grep -nP '[^\x00-\x7F]' main.tex references.bib sections/*.tex figures/*.tex   # sources are pure ASCII
```

- Page count: the last `[N` in `build/main.log`, or open the PDF. **Limit: 10 pages.**
- Stray build files in `report/` (`main.aux`, `main.log`, `main.synctex.gz`, ...) come from another editor build; they can be deleted.
- Overleaf zip (without build files): `../report_overleaf.zip`. Recreate after changes with
  `cd report && zip -r ../report_overleaf.zip main.tex references.bib IEEEtran.cls IEEEtran.bst sections figures`

---

## 4. Conventions used in the text

- **Style:** formal technical English, short paragraphs with bold run-in titles (as in the example report),
  numbers always with their source in the notes. No new analysis, no facts outside PROJECT_NOTES.md.
- **ASCII only** in the `.tex` files: `--` for ranges, `$\to$` for arrows, ` `` '' ` for quotes, `\ang{120}` for degrees.
- **Units:** siunitx, e.g. `\qty{28}{\GHz}`, `\qty{80}{\kilo\bps}` (= kbit/s), `\qty{35}{\dBm}`, `\qty{10}{\mebi\byte}`.
  `\dBm` and `\bps` are defined in `main.tex`; `group-digits=integer` and `retain-explicit-plus` are set.
- **Macros:** `\code{...}` for class/file names (typewriter), `\opt{name}` for a command-line option (`--name`).
  Long class names cannot be hyphenated: put them at the start of a sentence or rephrase if a line overflows.
- **Citations:** none in the text; see open item 6.
- **Measured values (user's rule, 2026-11-28):** any number in the text that is not shown in a table or figure
  is marked as coming directly from the measurements ("directly measured", "directly measured in the NR traces").
  The rule is stated once at the start of Section III and applied in III-A to III-H and IV; V and VI only repeat marked results. Each PDB is named as the standard value of its 5QI.
- **Cross-references:** `Section~\ref{sec:res-ue6}` etc. Labels: `sec:scenario`, `sec:scen-*`, `sec:config`,
  `sec:config-nr|qos|runs`, `sec:results`, `sec:res-sat|pcap|rem|ue6|delay|layers|ctrl|ra`, `sec:issues`,
  `sec:recs`, `sec:conclusion`; figures `fig:topology|latency|pcap|pcap-web|pcap-loss|rem|ue6|delay`;
  tables `tab:cli|bwp|nr|qos|runs|sat|layers|ctrl|ra`; equation `eq:qosweight`.
- **Floats:** `flafter` is loaded, so a figure or table never appears before its first mention.
  Captions follow the example: "Fig. 1." and "TABLE I." (caption package).

---

## 5. Open items and things to check

1. **Stray word in the introduction:** `sections/introduction.tex` line 6 reads "simulate caca a 5G
   non-standalone network". Remove "caca" unless it was intended.
2. **Names and student IDs:** `\author{...}` in `main.tex` has one line per member ("Name Surname, ID 000000"),
   still placeholders. The running header is empty (`\markboth{}{}`): only page numbers at the top.
3. **Facts taken from `main.cc`, not from the notes** (Section I): stationary UEs 50 m from their gNB at
   0/120/240 degrees; UE default route set by the EPC helper and a static default route on each remote host;
   the `--remBwpId` default 0. Confirm or remove.
4. **Wording that is a reading of a figure, not a number from the notes:** "consecutive RSRP samples differ by
   5-10 dB" (III-D); "the IPSD map shows the same lobe structure, strongest along the axis" (III-C);
   "voice line at UE0 is the higher one" (III-E).
5. **Derived numbers:** voice delay increase 0.7-3.5 ms and "three of the four voice flows" exceed the PDB
   (III-A, computed from `summary.csv`); UE6 passes the midpoint at t = 7 s and ends at x = 230 m (I-D).
6. **References (2026-11-28):** NOT cited in the text (user's request). `main.tex` lists every entry of
   `references.bib` with `\nocite{*}`, in file order, without numbers, each entry with a bullet (own
   `\thebibliography` definition in `main.tex`); repeated author names are written out (IEEEtranBSTCTL entry).
   Entries: ns-3, lectures L04, L05, L06. Don't add `\cite` commands back.
7. **Optional layout:** page 10 has about half a page free. Fig. 6 could go full width (`figure*`),
   but check that the report stays at 10 pages.
8. **Open technical question kept as open in the text:** why UE6's measured SINR at the cell edge is far below
   the REM best-beam SNR (III-D). Don't call it "noise-limited".
9. The "humanizer" / "remove-ai-marks" skills were not available in the writing session.

---

## 6. Submission folder (2026-11-28)

`../Assignment4_submission/` (zip: `../Assignment4_submission.zip`, 73 MB) holds what is handed in:
report PDF, `main.cc`, `results/` (normal run), `runs/A..D` (hard links to the original run data),
`runs/graphs`, `runs/run_all.sh` + `plot_*.py` (copies with relative paths), `screenshots/`,
`report_source/` and a `README.md`. Lecture slides, the assignment text, the example report,
notes and explainers are left out on purpose. **After any change to the report, copy
`report/main.pdf` to `Assignment4_submission/Assignment4_report.pdf` and the changed `.tex` files to
`report_source/`, then rebuild the zip.** Do not open files in `runs/A..D` of the submission for
writing: they are hard links and would change the originals too.

---

## 7. Presentation (2026-12-04)

`../Presentation/presentation.tex` (Beamer, BUT FEKT template `themevutlecture.sty`, 16:10), build with
`latexmk` in that folder -> `presentation.pdf` (aux files in `build/`). 18 pages: title, 4 section
divider pages (kept at the user's request) and 13 content slides for the 10-minute talk (scenario with IPs, NR config with slot/RBs,
traffic and QoS flows, saturation table A-D, latency graph (with the voice-stability reason for its own BWP), 2 PCAP slides,
REM, UE6, delay over time, "Also analysed" slide (layers, control messages, RA; one line each, details in the report), issues/recommendations and conclusions, both in the Conclusions section).
Preamble fixes: the theme's "6 on 1" pgfpages layout clashes with TeX Live 2025 (undefined before the
theme is loaded) and navigation symbols switched off. Same numbers as the report;
only facts from the report/notes. Figures are copies of `report/figures/` with the same trims.
