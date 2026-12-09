# Assignment 04 – 5G NR Simulation in NS-3 (MPA-KPM 26/27Z)

Iván Espiau (295597), Javier Villanueva (296723), Lara Cólogan (295211)

## Contents

| Path | Content |
|---|---|
| `Assignment4_report.pdf` | The report (10 pages) |
| `main.cc` | The simulation script (ns-3.48 with the 5G-LENA `nr` module, version 5.1) |
| `results/` | Output of the normal run (15 s, default options): NR traces, `flowmon.xml`, PCAP files of both remote hosts, `Ue6Measurements.txt`, `DelayOverTime.txt`, NetAnim file `mobile-anim.xml`, and the raw radio environment maps `nr-rem-bwp{0,1,2}.out` |
| `runs/A_reference/` … `runs/D_sat_voiceBWP_Qos/` | Output of the four saturation scenarios A–D (14 s each): `output_X.txt` (console output), NR traces, `flowmon.xml`, PCAP files |
| `runs/graphs/` | All graphs and `summary.csv` (FlowMonitor statistics of A–D) |
| `runs/run_all.sh` | Runs scenarios A–D in parallel |
| `runs/plot_*.py` | Scripts that produce the graphs from the output files |
| `screenshots/` | Wireshark screenshots of the normal-run PCAP and the NetAnim view of the topology |
| `report_source/` | LaTeX source of the report (IEEEtran class); build with `latexmk` in that folder |

## Runs

| Run | Command-line options | Output folder |
|---|---|---|
| Normal | none (15 s) | `results/` |
| A – reference | `--satRate=0Mbps --simTime=14 --netanim=0` | `runs/A_reference/` |
| B – web BWP saturated | `--satRate=150Mbps --simTime=14 --netanim=0` | `runs/B_sat_webBWP/` |
| C – voice BWP saturated, PF | `--bwpWeb=0 --satRate=150Mbps --scheduler=PF --simTime=14 --netanim=0` | `runs/C_sat_voiceBWP_PF/` |
| D – as C, QoS scheduler | `--bwpWeb=0 --satRate=150Mbps --scheduler=Qos --simTime=14 --netanim=0` | `runs/D_sat_voiceBWP_Qos/` |
| REM | `--rem=1 --remBwpId=0`, `1` and `2` | `results/nr-rem-bwp*.out` |

All runs use 14 s instead of 15 s because the 5G-LENA QoS scheduler stops scenario D at 14.36 s
(report, Section IV). Other options: `--gnbTxPower`, `--centralFrequency`, `--numerologyBwp0/1/2`,
`--ueSpeed`, `--bwpVoice`, `--RngRun` (report, Table I).

## How to reproduce

1. Copy `main.cc` to `ns-3-dev/scratch/mobile_project/main.cc` (ns-3.48 with the 5G-LENA `nr` module).
2. Build and run from `ns-3-dev`:
   ```bash
   ./ns3 build
   ./ns3 run "scratch/mobile_project/main"
   ./ns3 run "scratch/mobile_project/main --satRate=150Mbps --simTime=14 --netanim=0"
   ```
   The output is written to `scratch/mobile_project/results/`, relative to the working directory,
   so runs must be made one at a time or from different directories. A normal run takes about
   1.5 minutes, a saturated run 9–13 minutes and about 1 GB of disk space.
3. `runs/run_all.sh` starts A–D in parallel, each in its own folder. It expects ns-3-dev in
   `~/ns-3-dev`; set `NS3_DIR` otherwise.

## Graphs

Run from this folder (Python 3 with numpy and matplotlib); every script writes into `runs/graphs/`:

| Script | Input | Output |
|---|---|---|
| `python3 runs/plot_scenarios.py` | `runs/*/flowmon.xml` | `1_tx_rx_packets.png` … `5_jitter.png`, `summary.csv` |
| `python3 runs/plot_ue6.py` | `results/Ue6Measurements.txt`, `DlDataSinr.txt`, `RxPacketTrace.txt` | `6_ue6_signal_sinr.png` |
| `python3 runs/plot_delay.py` | `results/DelayOverTime.txt` | `7_delay_over_time_all.png`, `7_delay_over_time_per_ue.png` |
| `python3 runs/plot_rem.py` | `results/nr-rem-bwp*.out` | `8_rem_all_bwps.png` |

The images produced by the gnuplot scripts of the REM helper are not included: they have no text
or labels (report, Section IV), so the maps were redrawn with `plot_rem.py`.
