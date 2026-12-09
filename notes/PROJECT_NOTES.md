# Project notes: Assignment 4 (5G NR in ns-3 / 5G-LENA)

Working memory for Claude. These are not the report. They collect everything that was
set up, measured and explained, so a new chat can start from here.
Last updated: 2026-11-27 (all analysis done; see section 9 "Handoff" for writing the report).

---

## 0. How to work with the user
- The user is a student who writes the report themselves. Explain the concepts (theory + why)
  and don't write the report text unless asked.
- Comment style in `main.cc`: short `//` comments, often on the right of the line.
- The user wants to run the simulations themselves when asked. Give the commands, don't run them.
- Before deleting anything, ask which files are meant.

## 1. Files in `scratch/mobile_project/`
| File / folder | What it is |
|---|---|
| `main.cc` | The simulation, organised in blocks 0–12 (plus 10b NetAnim). Index in the header comment |
| `QoS_block8_explained.md` | Long explainer of block 8 (QoS, 5QI, GBR, packet filters, BWP mapping, schedulers, apps, metrics). Sections 10–12 hold the results and the issues; 14 has sentences the user can adapt |
| `PROJECT_NOTES.md` | This file |
| `Assignment_4.pdf` | The assignment text. Task 2.5 = QoS/saturation + REM |
| `MPA-KPM_L04/L05/L06_*.pdf` | Course slides |
| `project mobile_reference/lte-simulation.cc` | Reference LTE project the user was given |
| `Assignment 4 Code Walkthrough.html` | Earlier walkthrough of the code |
| `runs/run_all.sh` | Runs A–D in parallel (`--simTime=14 --netanim=0`). Each run writes to `runs/<name>/` |
| `runs/A_reference`, `B_sat_webBWP`, `C_sat_voiceBWP_PF`, `D_sat_voiceBWP_Qos` | Results of the 4 scenarios: `output_X.txt`, traces, flowmon.xml, PCAP (B–D ≈ 1 GB each, PCAPs kept by request) |
| `runs/results` | The normal 15 s run (default options, with `mobile-anim.xml`) |
| `runs/plot_scenarios.py` | Reads every `runs/<scenario>/flowmon.xml` (skips `results`), groups flows by ports/IPs, writes `runs/graphs/`: 1_tx_rx_packets.png (sent = received + lost), 2_mean_delay.png, 3_throughput.png, 4_latency_distribution.png (min–max line, median–p95 bar, mean diamond, dashed 5QI PDB; percentiles from FlowMonitor's 1 ms delay histogram, ±0.5 ms), 5_jitter.png, summary.csv (incl. p50/p95/p99/max, % over PDB). 6 panels: voice each way, web DL, web UL, saturating UDP, UE6. Added 2026-11-27 |
| `runs/run_params.sh` | Extra parameter scenarios E–J for the graphs (E/F satRate 50/100 Mb/s, G/H Tx 30/40 dBm, I `--numerologyBwp2=2`, J `--ueSpeed=20`), same pattern as run_all.sh. Not run yet (user runs it) |
| `runs/plot_ue6.py` | UE6 RSRP (both cells) / DL SINR / % corrupted blocks vs distance from gNB0 (top axis: distance from gNB1), handover + midpoint marked → `runs/graphs/6_ue6_signal_sinr.png`. Usage: `python3 scratch/mobile_project/runs/plot_ue6.py [results folder]` (default runs/results). Needs `Ue6Measurements.txt`. Added 2026-11-27 |
| `runs/plot_delay.py` | Delay over time per UE from `DelayOverTime.txt` → `runs/graphs/7_delay_over_time_all.png` (one line per UE, log axis) and `7_delay_over_time_per_ue.png` (one panel per UE, line per traffic type, window max shaded, UE6 handover marked). Usage: `python3 scratch/mobile_project/runs/plot_delay.py [results folder] [window s, default 0.5]`. Added 2026-11-27 |
| `runs/plot_rem.py` | All REM maps in one figure: rows BWP0/1/2, columns SNR / SINR (0 dB contour) / IPSD, with the gNBs, UEs and UE6 path drawn → `runs/graphs/8_rem_all_bwps.png`. Usage: `python3 scratch/mobile_project/runs/plot_rem.py [results folder]` (default ../results). Added 2026-11-27 |
| `../lab07/lab07.cc` | Lab 7. Its NetAnim code follows the same pattern as ours |

Output is always written to `scratch/mobile_project/results/`, relative to the current
working directory (block 2 calls `current_path(outputDir)`). So runs must be done one at a
time, or each from a different working directory.

## 2. The scenario (what main.cc builds)
- **Two gNBs** at (50,150) and (250,150), 25 m high, 200 m apart.
  - The scenario origin was shifted to (50,150) so every coordinate is positive in NetAnim.
- **UEs**, at 1.5 m height, placed by GridScenarioHelper:
  - UE0 & UE1 voice (UE i attaches to gNB i%2)
  - UE2–UE5 web
  - UE6 mobile, starting at (80,170) and moving +x at 10 m/s with ConstantVelocity
- **IP addresses:**
  - UEs: 7.0.0.2 … 7.0.0.8 (UE6 = 7.0.0.8)
  - RemoteHost0 = 10.1.0.2, RemoteHost1 = 10.2.0.2
  - SGi links between the remote hosts and the PGW: 5 ms. S1-U, S5 and X2 have 0 delay.
- **Core:** the EPC helper (NrPointToPointEpcHelper) creates the PGW, SGW and MME.
  - The MME is `NodeList::GetNode(pgw->GetId()+2)`.
- **Channel:** UMa, LOS, shadowing off, 28 GHz, 35 dBm total gNB power (≈30.2 dBm per BWP).
  - Channel update period 100 ms; ideal beamforming refreshed every 100 ms.
- **BWPs** (100 MHz each):

  | BWP | Frequency | Numerology | SCS | Slots per ms |
  |---|---|---|---|---|
  | BWP0 | 27.9 GHz | 2 | 60 kHz | 4 |
  | BWP1 | 28.0 GHz | 3 | 120 kHz | 8 |
  | BWP2 | 28.1 GHz | 4 | 240 kHz | 16 |

  The slot numbers in `RxPacketTrace.txt` tell which numerology (and so which BWP) a packet used.
- **QoS flows** (block 8), all created with `ActivateDedicatedQosFlow` + NrQosRule packet filters:

  | Traffic | 5QI | Type | Default BWP | Applications |
  |---|---|---|---|---|
  | Voice UE0↔UE1 | 1 | GBR | 0 | UdpClient/Server, 172 B every 20 ms = 80 kbit/s, port 5004 |
  | Web UE2–5 | 8 | Non-GBR | 1 | 3GPP HTTP client/server on port 80 (UE2,UE3 → RH0, UE4,UE5 → RH1) |
  | Mobile UE6 | 80 | Non-GBR | 2 | UdpClient on RH0 → UE6:6000, 1000 B every 4 ms = 2 Mbps, **downlink only** |
  | Saturation (`--satRate`) | 8 (same flow as web) | Non-GBR | web BWP | UDP DL to each web UE on port 4000 |

  - Apps start at 1.0 s and senders stop at simTime − 0.2 s.
  - 5QI parameters (Rel-19):
    - 5QI 1: priority 20, PDB 100 ms, PER 1e-2
    - 5QI 8: priority 80, 300 ms, 1e-6
    - 5QI 80: priority 68, 10 ms, 1e-6
    - 5QI 9 (default): priority 90
- **Handover:** `NrA3RsrpHandoverAlgorithm` with Hysteresis 3 dB, TimeToTrigger 256 ms, X2 between the gNBs.
- **Scheduler:** PF by default; `--scheduler=PF|RR|MR|Qos`.
  - QoS weight = (100 − priority) × potentialTput^α / avgTput
  - PF, RR and MR ignore the 5QI
- **Command-line options:**
  - `--simTime`, `--gnbTxPower`, `--centralFrequency`, `--numerologyBwp0/1/2`, `--ueSpeed`
  - `--scheduler`, `--bwpVoice`, `--bwpWeb`, `--satRate`
  - `--rem`, `--remBwpId`, `--netanim`
- **Outputs:** NR traces, PCAP of the two remote-host links, flowmon.xml, mobile-anim.xml.
  - Flow statistics at the end of stdout (block 12): Tx/Rx, throughput, mean delay, mean jitter, loss = (Tx−Rx)/Tx.

## 3. Changes made to main.cc (and why)
1. **BWP-switch fix (block 3):**
   ```cpp
   Config::SetDefault("ns3::NrUeRrc::BwpSwitchHysteresis", DoubleValue(1000.0));
   ```
   - In nr v5.1 the UE moves its primary BWP to the strongest one (default hysteresis 3 dB).
     The gNB then sends all of that UE's downlink there, through `BwpManagerGnb::m_uePrimaryBwp`,
     ignoring the 5QI→BWP mapping.
   - Before the fix, voice went to BWP1 and web + UE6 to BWP2 in the downlink. This was found
     from the slot numbers in RxPacketTrace.
2. **Scenario origin (50,150)** (blocks 3–4), so NetAnim shows every node inside its grid.
   The REM bounds (block 10) follow the origin.
3. **NetAnim (block 10b):**
   - The core positions are set with `AnimationInterface::SetConstantPosition` **before**
     the AnimationInterface is created (otherwise the core nodes get random positions):
     RH0/RH1 at y = 10, PGW at y = 45, SGW and MME at y = 80.
   - Colours: gNB red, voice green, web blue, UE6 orange, remote hosts purple, core grey.
   - `--netanim=0` disables it. It is also skipped with `--rem=1`.
4. **Block 8:** right-side comments only. The code itself is unchanged.
5. **UE6 RSRP/RSRQ trace (2026-11-27):**
   - Block 0: `g_ue6MeasFile`, `g_gnbPositions` (+ `<fstream>`, `<vector>`).
   - Block 1: sink `Ue6Measurement`.
   - Block 9: connected to `ReportUeMeasurements` of UE6's **BWP0** PHY (the RRC/A3 only uses ccId 0 reports), only when `!rem`.
   - Writes `results/Ue6Measurements.txt` every 200 ms, serving and neighbour cell:
     Time, x, distGnb0, distGnb1, CellId, isServing, RNTI, RSRP(dBm), RSRQ(dB).
   - These are the raw PHY values; the RRC applies layer-3 filtering on top.
   - Built and tested: the results are unchanged (handover still at 6.656 s).
6. **Delay-over-time recorder (2026-11-27):**
   - Block 0: `DelayBin`, `g_delayBins` [(UE, traffic, 100 ms window) → n, sum, max], `g_ipNames`.
   - Block 1 sinks:
     - `UdpRxDelay`: UdpServer `RxWithAddresses`; delay = now − SeqTs timestamp, one-way app-to-app
     - `HttpClientRxDelay`: ThreeGppHttpClient `RxDelay`, the time to receive a complete object
     - `HttpServerRxDelay`: ThreeGppHttpServer `RxDelay`, request uplink delay; the UE is identified by its IP
   - Block 9: hooks every UdpServer (traffic chosen by port: 5004 voice, 4000 saturating, 6000 mobile), the HTTP clients on the UEs and the HTTP servers on the remote hosts.
   - Block 12: writes `results/DelayOverTime.txt`: WindowStart, UE, Traffic, Packets, MeanDelay(ms), MaxDelay(ms).
   - Checked: the totals match FlowMonitor exactly (voice 16.08 / 17.32 ms, UE6 17.02 ms) and the results are unchanged.

## 4. How to run
```bash
cd ~/ns-3-dev
./ns3 run "scratch/mobile_project/main"                                    # normal run, 15 s
./ns3 run "scratch/mobile_project/main --satRate=150Mbps --simTime=14 --netanim=0"                         # B
./ns3 run "scratch/mobile_project/main --bwpWeb=0 --satRate=150Mbps --scheduler=PF --simTime=14 --netanim=0"  # C
./ns3 run "scratch/mobile_project/main --bwpWeb=0 --satRate=150Mbps --scheduler=Qos --simTime=14 --netanim=0" # D
./ns3 run "scratch/mobile_project/main --rem=1 --remBwpId=0"               # REM (then gnuplot); REMs were NOT regenerated after the origin shift
```
- Append `2>&1 | tee output_X.txt` to keep the output, then move `results/` to its own folder.
- Run times: normal ≈ 1.5 min; saturated runs 9–13 min each (≈700k packets).
- **Run D crashes at 14.36 s** with `NS_ASSERT weight > 0` in `nr-mac-scheduler-ue-info-qos.h:179`.
  - It's a bug in the 5G-LENA QoS scheduler: under saturation a UE can be left with potentialTput = 0.
  - Workaround: `--simTime=14` for all four runs. The simulation is deterministic, so the runs stay identical up to the crash point.
- NetAnim opened with no window: WSLg display issue (the app runs fine).
  Try Alt+Tab, `wsl --shutdown`, `wsl --update`, or test with xeyes.

## 5. Results (14 s runs, files in runs/*/output_X.txt)
| | A reference | B sat. web BWP (BWP1) | C web+sat on BWP0, PF | D same as C, Qos sched. |
|---|---|---|---|---|
| Voice UE0→UE1 (delay / jitter / loss) | 16.08 ms / 0 / 0 % | identical to A | 17.50 / 1.39 ms / 0.16 % | 16.80 / 0.83 ms / 0 % |
| Voice UE1→UE0 | 17.32 ms / 0 / 0 % | identical to A | 19.98 / 2.38 ms / 0.31 % | 20.83 / 2.98 ms / 0.63 % |
| Saturating UDP rx / loss / delay | – | 78–137 Mbps, 10–48 %, 174–300 ms | 79–108 Mbps, 28–48 %, 223–391 ms | 80–109 Mbps, 28–47 %, 222–388 ms |
| Web DL (server→UE) delay | 5.5–7.4 ms | 13–257 ms, loss up to 40 % | 194–420 ms, loss 12–45 % | 221–409 ms, loss 0–26 % |
| UE6 2 Mbps DL (rx / delay / loss) | 2.006 Mbps / 17.9 ms / 2.44 % | 2.018 / 17.0 ms / 1.84 % | 2.040 / 8.5 ms / 0.78 % | 2.040 / 8.5 ms / 0.78 % |
| UE6 handover start | 6.656 s (x = 146.6 m) | 9.656 s (176.6 m) | 9.856 s (178.6 m) | 9.856 s (178.6 m) |

- **Normal 15 s run** (runs/results):
  - handover at 6.656 s
  - voice 690/690 packets, 16.1 / 17.3 ms
  - UE6 flow 7: 3450 sent / 3372 received, 2.009 Mbps, mean 17.0 ms (min 5.3, max 201 ms), jitter 1.33 ms, loss 2.26 %
- **The flow IDs change between runs**, because FlowMonitor numbers flows in the order of their
  first packet. Always identify a flow by its IPs and ports, not by its number.

## 6. Key findings (ideas for the report)
1. **BWP isolation is the strongest QoS protection.**
   - In B the web BWP is fully saturated (Non-GBR flows lose 10–48 % with ≈200–300 ms delay),
     yet voice on BWP0 is **bit-for-bit identical to A**.
   - Separate BWPs = separate resources, separate schedulers and separate frequencies.
2. **Sharing a BWP with a saturated load degrades voice only slightly** (C, D).
   - Voice still gets 80 kbit/s, delay +1–3.5 ms, jitter 1–3 ms, loss ≤ 0.6 %, and a few packets beyond the 100 ms PDB (max ≈ 117–119 ms).
   - **The cause is inter-cell interference, not lack of resources.** Both gNBs transmit at full
     power on BWP0 all the time, so the voice DL SINR drops from 36–51 dB to ≈13.7 dB and up to
     52 % of voice TBs need a HARQ retransmission.
3. **QoS scheduler vs PF (D vs C):** almost no difference.
   - PF already favours a low-rate UE (its average throughput is small, so its PF metric is high).
   - No scheduler in the serving cell can remove interference from the neighbouring cell.
   - The Non-GBR flows look about the same in C and D.
4. **Non-GBR traffic absorbs the congestion.**
   - Saturating UDP: large RLC queues → delays of hundreds of ms and buffer losses.
   - TCP web flows: DL delay goes from ≈5–7 ms to ≈200–400 ms, with retransmissions.
5. **UE6 (flow 7) losses come from the cell edge, not from the handover procedure.**
   Per-second DL trace on BWP2 (normal run):
   - SINR is 12–20 dB at 2–4 s.
   - It falls to −6 … −12 dB at 4–9 s (x ≈ 120–170 m), with 40–64 % of TBs corrupted.
   - It is back to 19–27 dB after 10 s.
   - The handover's random access takes only ≈1 ms.
   - Minimum delay 5.3 ms = 5 ms SGi link + ≈0.3 ms over the air. The higher mean and the
     201 ms maximum come from HARQ retransmissions and queueing at the edge.
6. **Only one flow involves UE6:**
   - Its only application is one-way UDP (no ACKs), and FlowMonitor counts one flow per direction of a 5-tuple.
   - The handover does not create a new flow: UE6 keeps IP 7.0.0.8 (the PGW is the anchor); only the GTP tunnel moves to gNB1.
   - Web traffic gives 2 flows per UE (TCP data + ACKs); voice gives 2 (one app per direction).
7. **Flow 3 in A (UE4 uplink TCP, 7 sent / 6 received, "14 % loss") is one lost SYN.**
   - The first SYN at 1.000 s rode in an UL TB at 1.01249 s sent with MCS 22 (from a 19 dB
     estimate) while the real SINR was 12.9 dB. BLER 0.998, corrupt, no HARQ retransmission
     seen in the trace.
   - TCP resent the SYN after `ConnTimeout` = 3 s; it arrived at 4.106 s. The 56 missing bytes are that SYN.
   - D has no loss only by chance: on BWP0 the timing is different, and the saturation is
     **downlink only** while flow 3 is uplink.
   - With other seeds A gives 16/16, 53/53, 9/9.
   - The real saturation effect on UE4 shows in its **DL** web flow: ≈221 ms in D vs 5.5 ms in A.
8. **The handover time is random, not a QoS effect.**
   - A3 needs gNB1 to be 3 dB stronger for 256 ms. Near the edge, fast fading makes the crossing moment random.
   - Test runs of scenario A with no load gave: RngRun 2 → 9.056 s, RngRun 3 → 10.056 s, RngRun 4 → 8.456 s.
   - With a 1 Mbps load: 8.856 s; with 1 Mbps on BWP0: 10.256 s.
   - So the handover moves between **6.7 and 10.3 s with no congestion at all**.
   - Extra traffic changes the order in which the channel model draws random numbers (a channel is refreshed every
     100 ms when a link is used), so UE6 gets a different fading sequence.
   - The handover start times are quantised to 200 ms steps, the UE measurement report period.
   - A's handover at 146.6 m, before the 150 m midpoint, is an "early by fading" case.
   - A proper comparison would need several seeds (`--RngRun=1..N`) and their average.
9. **The web packet counts are small and random** (3GPP HTTP: reading time mean 30 s, main object 10710 B,
   embedded objects 7758 B, parsing time 130 ms). A single lost packet can therefore mean 14–40 % "loss".
   Comment on it, don't over-interpret it.

10. **Latency distribution (runs/graphs/4_latency_distribution.png, summary.csv), added 2026-11-27:**
    - Voice A/B: 16.1 / 17.3 ms, constant (jitter 0). C/D: median 16.5–18.5 ms, p95 ≤ 22 ms, but a tail
      up to 117–119 ms → 1–4 packets over the 100 ms PDB (0.16–0.63 %), within 5QI 1's 10⁻² error budget.
    - Web DL: median 6.5 ms in A → 107 ms in B → 280–380 ms in C/D; 10 % (B) and 44–54 % (C/D) of packets
      over the 300 ms PDB. Web shares ONE QoS flow (same RLC queue) with the saturating UDP, so web packets
      wait behind the UDP backlog. That's why web latency follows the UDP latency.
    - Saturating UDP: median 210–320 ms, max 600–760 ms = queueing in the 10 MiB RLC buffer; jitter is tiny
      (0.2 ms) because the queue is always full, so every packet waits about the same.
    - Web UL barely changes (saturation is downlink only).
    - UE6: median 5.5 ms (5 ms SGi + ≈0.5 ms radio) but p95 ≈ 100 ms in A/B (cell edge before the handover,
      HARQ retransmissions) vs 5.5 ms in C/D. 16 % (A/B) / 4 % (C/D) of packets over 5QI 80's 10 ms PDB.
      Caveat: the 5 ms SGi "Internet" link is outside the 5G system but inside FlowMonitor's delay.
    - Mean vs median: UE6 in A has mean 17.9 ms but median 5.5 ms. The mean hides the tail.

11. **Control messages + random access (normal run, runs/results, 15 s), added 2026-11-27:**
    - Message counts as sent (gNB PHY Txed / UE PHY Txed):
      - MIB 3000, SIB1 3000 (BWP0 only, the primary; each gNB sends 1 per 10 ms frame, MIB in subframe 0, SIB1 in subframe 5)
      - RAR 3 (one per cell for the initial access, carrying all the preambles of that cell, + 1 for UE6's handover)
      - RACH_PREAMBLE 8 (7 initial + 1 handover)
      - DL_DCI 1380/191/15812 on BWP0/1/2
      - DL_CQI and DL_HARQ: the same counts, one per DL TB
      - SR 2760 (BWP0, voice UL) / 177 (BWP1, web UL), none on BWP2 because UE6 has no UL data
      - BSR 5072 sent by the UE MAC, 4378 received by the gNB MAC (it rides in the UL TB, so it is lost when the TB is corrupt)
      - SRS 5244/10489/20977: every UE every 80 slots = 20/10/5 ms on BWP0/1/2
    - The gNB-side trace prints UL grants as "UL_UCI"; they are UL_DCIs.
    - The UE PHY "Rxed" counts are ≈3.5× the Txed counts, because every UE of the cell hears every DCI.
      The UE MAC filters them by RNTI.
    - RRC messages (Setup, Reconfiguration, Measurement Report, handover command) and X2 messages
      are NOT in these traces: UseIdealRrc=true (default) delivers them instantly, without radio
      resources.
    - **Initial RA timeline (all 7 UEs):**
      - MIB at 0 ms, SIB1 at 5 ms
      - preamble sent at 16.48 ms, received by the gNB at 16.50 ms
      - RAR sent at 17.000 ms (next subframe), received at 17.018 ms (1 OFDM symbol ≈ 17.9 µs on numerology 2)
      - RA took **1.018 ms** for every UE; "RRC connection established" at the same 17 ms, because RRC is ideal
      - No collisions: the 4 UEs of cell 1 and the 3 of cell 2 picked different preamble IDs (RAPID), so one RAR per cell answered all of them
    - **Handover RA (UE6):** contention-free (dedicated preamble, ID 52, from the target cell)
      - preamble at 6.65648 s, RAR at 6.65702 s, **1.017 ms**
      - The interruption is short because RRC and X2 are ideal (0 delay)

12. **Throughput per layer, App vs PDCP vs RLC vs MAC (normal run, runs/results), added 2026-11-27:**
    - Sources:
      - App/IP: FlowMonitor (rxBytes = IP bytes)
      - PDCP/RLC: NrDl/UlPdcpStatsE2E.txt and NrDl/UlRlcStatsE2E.txt
      - MAC: NrDl/UlMacStats.txt (scheduled TBs)
      - MAC decoded / retransmissions: RxPacketTrace.txt (corrupt=0, rv>0)
      - Throughput = bytes × 8 / 13.8 s (apps active 1.0–14.8 s)
    - Trace quirks:
      - The RLC/PDCP E2E files contain a single line labelled "0–0.25 s", but the values are the WHOLE-run totals.
      - NrDlMacStats logs only new transmissions (rv = 0). DL HARQ retransmissions appear only in RxPacketTrace.
      - RxPacketTrace has duplicated lines: use `sort -u`.
      - In DL MAC stats IMSI = 0: map cell + RNTI to the UE
        (cell 1: RNTI 1 = UE0, 2 = UE2, 3 = UE4, 4 = UE6; cell 2: 1 = UE1, 2 = UE3, 3 = UE5, 4 = UE6 after the handover).
    - RLC mode = **UM** (NrHelper switches the default RLC_SM to UM when an EPC is used). No ARQ, so HARQ is the only retransmission layer.
    - **Voice DL to UE0** (690 packets, 1 TB each):

      | Layer | Bytes per packet | Throughput |
      |---|---|---|
      | App payload | 172 B | 68.8 kbit/s |
      | IP (+UDP 8, IP 20) | 200 B | 80.0 kbit/s |
      | PDCP (+2 B) | 202 B | 80.8 kbit/s |
      | RLC (+2 B UM header) | 204 B | 81.6 kbit/s |
      | MAC TB | ≈270 B (subheader + padding, TB size quantised by RBs × MCS) | **108.0 kbit/s** |

    - **Voice UL from UE0:**
      - PDCP 80.8 → RLC 83.2 kbit/s: 2070 RLC PDUs = **3 segments per packet**, because the first grant after an SR is small
        **Checked 2026-12-09 with NS_LOG (NrUeMac + NrRlcUm, 1.25 s run, UE0 packet at 1.040 s):**
        - 1.040: PDCP PDU 202 B (172 B voice + 8 UDP + 20 IP + 2 PDCP) in the RLC; BSR 204 → SR (no grant yet)
        - 1.0413: bootstrap grant (scheduler asks 12+2+3 = 17 B, smallest allocation = 88 B TB at MCS 28):
          88 − 3 MAC subheader − 5 short BSR = 80 → RLC PDU 2 B header + **78 B** segment; 124 B left
        - 1.0428: grant for the BSR → RLC gets exactly its reported queue (124 B) but needs 2 B header → **122 B** segment, **2 B left**
          (the RLC reports the leftover segment without the header it will need: ns-3 LTE-style RLC UM accounting quirk)
        - 1.0528: BSR "4" for the 2 leftover bytes (≈ 10 ms later, cause of the gap not checked) → grant 1.0543 → **2 B** segment (4 B PDU = the min 4 in the stats)
        - Packet complete ≈ 1.0543 → ≈ 14–15 ms: most of the 15 ms voice UL delay is waiting for those last 2 bytes.
        - UE1's first segment is 51 B (smaller bootstrap TB in cell 2). RLC UL stats: PDU size min 4, mean 69.3, max 194.
      - MAC 142.1 kbit/s: padding + BSR MAC CE
      - UE1's UL MAC incl. HARQ retransmissions: 177.0 kbit/s (60 kB retransmitted)
    - **UE6 DL 2 Mbps:**

      | Layer | Throughput |
      |---|---|
      | App sent / received | 2000.0 / 1954.8 kbit/s |
      | IP received (FlowMonitor) | 2009.5 kbit/s |
      | PDCP tx / rx | 2059.4 / 2013.4 kbit/s (1030 B = 1028 + 2) |
      | RLC tx / rx | 2070.7 / 2033.0 kbit/s |
      | MAC new | 2149.6 kbit/s |
      | MAC decoded | 2110.8 kbit/s |
      | **MAC incl. retransmissions** | **2915.0 kbit/s** |

      - RLC: 9728 PDUs for 3449 SDUs = **2.8 segments per packet** (small TBs at the cell edge). RLC overhead = 9728 × 2 B = 19456 B exactly.
      - MAC: 6084 of 15812 TBs were HARQ retransmissions (rv 1/2/3), +1.32 MB on air (+36 %).
      - 77 SDUs lost after HARQ gave up (RLC UM doesn't recover them) → the app loss of 2.26 %.
    - **Web DL UE5:**
      - 277 PDCP SDUs → only 109 RLC PDUs. 5G-LENA's RLC (LTE-derived) **concatenates** several SDUs into one PDU; in real NR, concatenation was removed and the MAC multiplexes instead.
      - MAC overhead only +0.7 % (big TBs, little padding).
    - Discussion points:
      - Overhead per layer is fixed per packet, so small packets (voice +16 % from headers, +57 % at MAC) suffer far more than large ones (UE6 +3 % IP, +7 % MAC).
      - The MAC throughput "on air" is higher than the app throughput (headers + padding + HARQ). The "received" throughput drops layer by layer when blocks are lost.
      - No ROHC: in real VoNR, ROHC compresses the 40 B IP/UDP/RTP headers to ≈3 B.

13. **UE6 signal level + SINR vs distance (graph 6_ue6_signal_sinr.png), added 2026-11-27:**
    - Geometry: UE6 moves on y = 170, i.e. 20 m beside the gNB line; x from 80 m (t = 0) at 10 m/s.
      The geometric midpoint is 102 m from both gNBs. Apps start at 1 s, so the SINR starts at about 45 m from gNB0.
    - **RSRP (BWP0):**
      - Serving cell 1 falls from about −101 to −120 dBm; neighbour cell 2 rises from about −122 to −108 dBm.
      - Fluctuations of ±5–10 dB between 200 ms samples (fast fading); the 1 s average shows the trend.
      - The curves cross around 80–100 m from gNB0.
    - **Handover at 6.661 s (first data block from cell 2), 98.7 m from gNB0** (x = 146.6 m),
      slightly BEFORE the midpoint: fading made cell 2 look ≥ 3 dB stronger for 256 ms (finding 8).
      After the handover the new serving cell stays stronger, so there is no ping-pong.
    - **SINR (BWP2, data):**
      - 12–20 dB near gNB0 (55–70 m).
      - Collapses in the edge zone, ≈70–125 m from gNB0: −10…+5 dB, deep fades to −25 dB.
      - Recovers to 20–25 dB as UE6 approaches gNB1 (≈40 m away).
      - Slightly lower again very close to a gNB (45 m from gNB0, < 30 m from gNB1): the UE is below the 25 m high
        array's main lobe (steep elevation angle).
      - The edge zone continues ≈25 m AFTER the handover: UE6 is then ≈100 m from both gNBs, so even the better cell is weak.
    - **Errors:**
      - Corrupted DL blocks are 20–100 % per 100 ms between ≈70 and 128 m, plus a few near gNB0, and almost 0 beyond 130 m.
      - This is where the HARQ retransmissions (finding 12) and the 2.26 % loss (finding 5) come from.
    - **Why RSRP on BWP0 but SINR on BWP2** (the user asked):
      - UE6 is attached to ONE cell and uses all 3 BWPs of it at once; the BWPs are slices of the same carrier, so the position is the same.
      - BWP2 carries its data (5QI 80). BWP0 is the primary BWP (MIB/SIB1, RA, handover measurements).
      - Only ccId 0 reports trigger A3 (`nr-ue-rrc.cc` ≈ line 1303: `if (params.m_componentCarrierId != 0) triggering = false`).
      - RSRP on BWP2 would show the same trend, but a different fading pattern and ≈ +6 dB
        (RSRP is per subcarrier; BWP2 has 4× fewer subcarriers than BWP0 for the same power).
      - Report sentence: "RSRP is measured on the primary BWP (BWP0), which 5G-LENA uses for the
        handover decision, while SINR is measured on BWP2, which carries UE6's data."
      - Optional, not done: also trace BWP1/2 with a BWP column.
    - **Interpretation (revised after the REM, see finding 15):** in the normal run only UE6 has data on BWP2,
      and gNB1 sends no DL data there before the handover. Yet the measured SINR is far below the REM best-beam SNR (≈ 30 dB).
      The cause is not settled (fading of one channel realisation, beam updates, other-cell signals).
      Don't claim "noise-limited" in the report without checking.
    - **Recommendations:**
      - lower hysteresis / TTT (earlier handover; the risk is ping-pong)
      - denser gNBs or more power at the cell edge
      - more frequent beam updates for moving UEs
      - RLC AM for UE6 if loss matters more than delay

14. **Average delay of each UE over time (graphs 7_*), normal run, added 2026-11-27:**
    - Delay definitions:
      - voice, UE6 and saturating traffic: one-way packet delay
      - web DL: time to download one complete object (server sends it → last byte received)
      - web UL: one-way delay of a request
    - **Voice: flat 16.08 ms (to UE1) / 17.32 ms (to UE0) for the whole run, zero jitter.**
      - Split: UL PDCP delay 15.08 ms (UE0) / 16.32 ms (UE1) + DL ≈ 1.0 ms (PDCP stats), and the UE→PGW→UE core path has 0 delay.
      - So ≈ 94 % of the voice delay is **UL access**:
        - SR → wait for the grant → a small first grant (the packet is sent in 3 RLC segments) → BSR → a bigger grant
      - Recommendation: configured grants / semi-persistent scheduling for VoNR would remove most of it.
    - **UE6 (graph 7):**
      - 5.5 ms (= 5 ms SGi + ≈ 0.5 ms radio) while it is close to a gNB (2–4 s, after 9.3 s).
      - Window mean 35–80 ms (max ≈ 200 ms) in 4–6.5 s and 8–9 s = the edge zone of graph 6.
      - ≈ 16 ms in 1–2 s (link adaptation settling, the low SINR at the start).
      - ~~No spike at the handover~~ **CORRECTED 2026-12-09: there IS a handover spike, hidden by the 0.5 s plot windows.**
        DelayOverTime.txt (100 ms windows): 6.6 s window only 15 of 25 packets, 6.7 s window 33 packets, mean 42.6 ms, max 102 ms;
        6.3–6.5 s and 6.8+ s are 5.6–5.9 ms. Averaged over 0.5 s this gives the ≈ 15 ms point (3× the 5.5 ms baseline).
        So ≈ 100 ms interruption (packets held then delivered in a burst), not the 1 ms RA time. Report results.tex ≈ l.429 and slide 14 still say "no peak".
        **Mechanism (checked in RxPacketTrace, DL BWP2 = UE6 only, rnti 4 in both cells):**
        - Radio gap is only ≈ 8 ms: last TB from cell 1 at 6.65356 s, first TB from cell 2 at 6.66124 s.
        - Then ≈ 85 ms in cell 2 with SINR stuck at ≈ −3.5 dB, MCS 0–6, small TBs (84–323 B), many corrupt TBs/HARQ retx
          → service rate below the 2 Mbps arrival rate → queue builds.
        - At 6.7454 s SINR jumps to ≈ +4 dB and MCS goes back to 8–20: most likely the next ideal-beamforming update
          (BeamformingPeriodicity = 100 ms, main.cc l.371), i.e. the beams were still aimed for the old cell until then
          (not proven: beam update times not logged).
        - Before the HO (6.53–6.65 s, cell 1) SINR was already ≈ −1…+1 dB with MCS 6–12 and lots of HARQ retx (edge zone).
        - So: handover-related, but the delay comes from ≈ 85 ms of very low rate after the HO (stale beam / link adaptation
          restart in the target cell), not from a 100 ms gap in transmission.
      - The second bump (8–9 s) is AFTER the handover: UE6 is still ≈ 100 m from gNB1.
    - **Web:** very few points.
      - The 3GPP HTTP reading time (mean 30 s) means ≈ 1 page per UE in 15 s: UE2 1 object, UE3 14, UE4 1, UE5 39.
      - Requests (UL): 16–18 ms (UL access ≈ 12 ms + 5 ms SGi).
      - Objects (DL): 5.5–8 ms, up to 18 ms for one larger object.
      - For more web points, run longer (e.g. `--simTime=60`).
    - Saturated runs (A–D in runs/) don't have DelayOverTime.txt yet; they'd have to be rerun with the new main.cc (≈ 10 min each). Optional.

15. **REM maps (user ran `--rem=1 --remBwpId=0/1/2` on 2026-11-27; files in scratch/mobile_project/results):**
    - Files:
      - `nr-rem-bwpN.out`: columns x, y, z, SNR, SINR, IPSD, SIR; the SIR column is 0, not computed in this mode
      - gnuplot PNGs (`nr-rem-bwpN-snr/sinr/ipsd/sir.png`), made with `gnuplot nr-rem-bwpN-plot-rem.gnuplot` in results/.
        They have NO text (Helvetica font missing; fix with `sudo apt install fonts-urw-base35` or gsfonts), and the node
        labels in the script come after the plot commands, so they never appear. Use the Python figure (8_rem_all_bwps.png) instead.
    - Grid: x −50…350 (4 m steps), y 50…250 (2 m steps), z = 1.5 m.
    - Mode **COVERAGE_AREA**:
      - SNR = best beam pair to the best gNB, no interference (coverage)
      - SINR = WORST case: the other gNB also beams at the point and transmits all the time
      - IPSD = interference PSD
    - Coverage:
      - SNR 0.7–58 dB, > 0 dB everywhere, mostly 20–40 dB → the whole 400 × 200 m area is covered.
      - The X-shaped dark bands and arcs, symmetric around each gNB, are the nulls / side lobes of the 4×8 array
        and the element pattern, seen at different elevation angles (the gNB is 25 m high).
    - Worst-case SINR −19…55 dB, **15 % of the area < 0 dB**: the zone between the gNBs AND the gNB axis
      (y = 150), where both gNBs see the point in LOS near their boresight.
    - Per UE (BWP0, SNR / worst-case SINR):

      | UE | SNR | Worst-case SINR |
      |---|---|---|
      | UE0 (100,150) | 36 dB | **≈ 0 dB** |
      | UE3 (300,150) | 37 dB | 6 dB |
      | UE1 / UE5 | 23 dB | 16 dB |
      | UE2 / UE4 | 23 dB | 18–19 dB |

    - UE6 path (y = 170): SNR ≈ 30 dB all along; worst-case SINR 5 → 12 dB (x ≈ 100) → **≈ 1–3 dB for x = 122–162** → 15–20 dB at x ≈ 200.
      This is the cell-edge zone where the handover (x = 146.6) and the losses happen.
    - **The REM does NOT show hysteresis/TTT (checked in nr-radio-environment-map-helper.cc, 2026-12-09):**
      every pixel is computed alone, with no time and no mobility, and the helper keeps the MAX over the gNBs
      (`GetMaxValue(snrsPerBeam / sinrsPerBeam)`) = ideal, instantaneous best-server association. The A3 handover
      (3 dB, 256 ms) is an RRC procedure of a moving UE, so it cannot appear in a static map. Its effect (UE kept
      on the weaker old cell just after the crossover → serving SINR below the best-server SINR) only shows along
      a trajectory, i.e. in 6_ue6_signal_sinr.png. Expected size (no fading/shadowing): pure 3GPP UMa LOS path
      loss (22·log10 d3D, breakpoint ≈ 4.5 km so never reached) gives an RSRP-difference slope ≈ 0.17 dB/m at the
      midpoint → the 3 dB point is at x ≈ 167 m (t ≈ 8.7 s); the 1 s averaged curves of the run look steeper
      (≈ 0.3 dB/m → ≈ 10 m). + TTT 256 ms × 10 m/s ≈ 2.6 m → handover ≈ 12–20 m after the midpoint in theory.
      Fast fading (5–10 dB per 200 ms sample) and shadowing (σ = 4 dB in UMa LOS) are larger than that, which
      is why the normal-run handover came at x = 146.6 (BEFORE the midpoint).
      The dark band at x ≈ 122–162 in the worst-case SINR map is interference geometry (both gNBs in LOS, equal
      distance), not a handover effect.
    - **All 3 BWPs are practically identical:** same power per BWP, same 100 MHz bandwidth, ≈ the same frequency → same path loss.
      The numerology doesn't change the SNR (same power spectral density). So BWP differences in the results come from
      load/scheduling/slot length, not from coverage.
    - Link to the results: the REM is an upper bound on interference. In A the voice SINR was 36–51 dB (the
      neighbour beams at its own UEs). In C/D, with the neighbour fully loaded on BWP0, it was ≈ 13.7 dB: in between.
    - **Open question (not resolved):** UE6's simulated data SINR on BWP2 (−10…+5 dB at x ≈ 120–170) is far below
      the REM best-beam SNR (≈ 30 dB) and closer to the REM worst-case SINR. But gNB1 sends no DL data on BWP2
      before the handover (checked in RxPacketTrace), so finding 13's claim "noise-limited, not interference" is
      NOT confirmed. Possible causes: fast fading of the single channel realisation vs the REM average, beam
      update every 100 ms, or other-cell signals. Say it carefully in the report, or investigate further.

16. **PCAP analysis (tshark on results/ = the user's normal run, and runs/A vs runs/C), added 2026-11-27:**
    - **What is captured:**
      - `pcap-remote-host-0-12-1.pcap` / `-1-13-1.pcap` = the p2p SGi link RemoteHost ↔ PGW (node 12/13, device 1), PPP encapsulation, plain IP (no GTP).
      - Timestamps = simulation time.
      - Only traffic to/from the remote hosts: web (TCP 80), UE6's stream (UDP 6000), the saturating UDP (4000).
      - **Voice is NOT in the PCAPs** (UE→PGW→UE never reaches a remote host).
      - The capture point is at the server, so DL packets are seen when SENT and UL packets when they ARRIVE.
        Radio losses are invisible directly; they show up only as TCP dup ACKs/retransmissions or as missing UL packets.
        Example: UE4's lost first SYN is not in the PCAP, only the retransmission at 4.106 s.
    - **Normal run:**
      - RH0: 3607 frames, 3.68 MB = 3450 UDP (UE6, 1030 B frames) + 157 TCP (UE2, UE3)
      - RH1: 454 TCP frames (UE5 444, UE4 10)
      - Wireshark shows TCP, not HTTP: the ns-3 3GPP HTTP payload is a binary header, not HTTP text.
    - **Web session (UE5, RH1):**
      - SYN at 1.0176 s → ACK 11.6 ms later
      - request = 350 B; main object 2634 B (1460 + 1174)
      - ≈ 0.5 s pause (parsing time) → embedded objects requested one by one (459, 1103, 116, 369 B …), one request every ≈ 23 ms (RTT)
      - then a large object sent in a burst of 10 × 1460 B segments (TCP initial window)
      - TCP RTT (ack_rtt) min 11.5 ms = 2 × 5 ms SGi + DL + UL radio; mean 20–22 ms, max 212 ms
      - 5 DL segments lost at ≈ 1.79 s → 3 dup ACKs → fast retransmit (2) + retransmissions (3).
        This matches PDCP DL 277 sent / 272 received and FlowMonitor's 1.8 % loss.
    - **Saturated run C (RH0):**
      - 346 k frames, 493 MB in 12.8 s
      - UDP 4000: 53 572 frames per 2 s, constant (≈ 153 Mbps per UE incl. headers)
      - **The PCAP shows the OFFERED load; FlowMonitor shows what is received (78–108 Mbps).** The difference is lost in the RLC/radio.
      - Web TCP: only 35 frames in the first 2 s (93 in A); 12 retransmissions + 2 spurious retransmissions; RTT mean 813 ms, max 8.6 s (A: 20 ms)
      - The same segment to UE2 (Seq 43801) was resent at 3.17, 5.38, 9.81 s: **RTO exponential back-off** → the web is stalled for seconds
      - Spurious retransmissions = the delay (bufferbloat) is longer than TCP's timeout, so packets that weren't lost get resent
    - **Wireshark steps for screenshots:**
      - Statistics → Conversations (IPv4/TCP/UDP tabs)
      - Statistics → I/O Graphs: `udp.dstport==4000`, `tcp.port==80`, `tcp.analysis.retransmission`
      - Statistics → TCP Stream Graphs → Round Trip Time / Stevens (time-sequence) on a web stream
      - Analyze → Expert Information
      - Display filters: `tcp.flags.syn==1`, `tcp.analysis.retransmission`, `tcp.analysis.duplicate_ack`, `ip.addr==7.0.0.7`
      - Opening the 500 MB saturated PCAPs is slow: filter first, or save a filtered copy (`tshark -r in.pcap -Y "tcp.port==80" -w web.pcap`)

### 6b. Control messages: purpose of each type (for the report question, 2026-11-27)
gNB → UE:
| Message | Purpose |
|---|---|
| MIB | Broadcast every 10 ms (subframe 0). Minimum information to decode the cell (SFN, numerology of the control channel). The first thing a UE reads |
| SIB1 | Broadcast every 10 ms (subframe 5). Cell identity and access parameters, incl. the RACH configuration |
| RAR (Msg2) | Answer to a preamble: timing advance, temporary RNTI, first UL grant. One RAR can answer several preambles |
| DL_DCI | DL allocation: RBs, MCS, HARQ process for this slot. One per DL TB |
| UL_DCI | UL grant: when/where the UE may transmit (data, and SRS slots). Called `UL_UCI` in the gNB trace |

UE → gNB:
| Message | Purpose |
|---|---|
| RACH_PREAMBLE (Msg1) | Starts random access ("I'm here") |
| SR | 1-bit "I have UL data, give me a grant" |
| BSR | How many bytes are waiting in the UE buffer, so the scheduler can size the grant (MAC CE inside UL data) |
| DL_CQI | DL channel quality → MCS selection (link adaptation) |
| DL_HARQ | ACK/NACK for each DL TB → retransmission or not |
| SRS | Sounding signal for UL channel estimation (UL SINR, beam) |

Points to comment on:
- BWP0's DL_DCI count (1380) = the number of voice packets: 1 voice packet = 1 TB.
- BWP2: 15812 TBs for 3450 UE6 packets (≈4.6 per packet), because of the cell edge (low MCS, HARQ retransmissions).
- UE6 has no SR or BSR (DL-only traffic).
- About 2 SRs per voice packet (the SR is repeated until the grant arrives).
- The 1:2:4 SRS ratio comes from the numerology.
- Why 1.018 ms:
  - ≈0.48 ms waiting for the PRACH opportunity
  - ≈0.5 ms until the next subframe boundary, where the RAR is scheduled
  - 18 µs = 1 OFDM symbol (numerology 2) for the RAR
- The real 4-step RA also has Msg3 (RRC Setup Request) and Msg4 (RRC Setup / contention resolution), which add a few ms.
  Here they are ideal (instant). Call 1.018 ms the MAC-level RA time (Msg1→Msg2).
- A preamble collision (same ID) would cause a back-off and a longer RA. It didn't happen here.

## 7. Issues encountered (for that section of the report)
1. Core nodes at random positions in NetAnim → `SetConstantPosition` before the AnimationInterface is created.
2. Negative coordinates outside the NetAnim grid → scenario origin moved to (50,150).
   The results stayed the same except ≈0.3 % on UE6's flow.
3. NetAnim with no window under WSL → WSLg display issue.
4. **The downlink ignored the 5QI→BWP mapping** (nr v5.1 primary-BWP switch) → hysteresis 1000 dB.
   The first batch of saturation runs was invalid and was rerun.
5. **QoS scheduler assert** (`weight > 0`) in run D at 14.36 s (found with gdb) → all runs at 14 s.
6. Saturated runs are slow (≈700k packets, 9–13 min each) and produce ≈1 GB of PCAP + traces each.

## 7c. Recommendations (each one backed by a finding), discussed 2026-11-27
1. **Protect GBR traffic with its own BWP** (finding 1: voice identical in A and B).
   - If voice must share a BWP, a QoS-aware scheduler alone is not enough (finding 3: D ≈ C), because the damage
     is inter-cell interference, not missing resources (finding 2).
2. **Cut the voice uplink delay** (finding 14: ≈ 15 of the 16–17 ms is UL access: SR → small grant → BSR → grant).
   - Configured grants / semi-persistent scheduling every 20 ms for VoNR.
   - Also a bigger first grant after an SR (to avoid the 3 RLC segments, finding 12).
3. **Header compression (ROHC) for voice** (finding 12): 40 B IP/UDP/RTP → ≈ 3 B; voice headers cost +16 % and the MAC +57 %.
4. **Inter-cell interference coordination** (REM finding 15: worst-case SINR ≈ 0 dB on the gNB axis, 15 % of the area < 0 dB;
   voice SINR 36–51 → 13.7 dB in C/D):
   - coordinated beamforming / scheduling (CoMP)
   - different BWPs (frequency reuse) for the voice of neighbouring cells
   - sectorisation (bonus task 2)
   - downtilt / power control
   - not placing gNBs boresight-to-boresight in LOS
5. **Stop bufferbloat in the Non-GBR flows** (findings 4 and 10: 200–760 ms delays from the 10 MB RLC buffer).
   - Smaller RLC buffer or AQM.
   - Put the web traffic in a different QoS flow from the bulk UDP: they share one RLC queue, so the web waits behind the UDP backlog.
   - Rate-limit / admission control for the saturating source (MBR).
6. **Mobility / cell edge** (findings 5, 8, 13, 14: a 70–125 m edge zone, SINR −10…+5 dB, delay 35–80 ms, 2.3 % loss).
   - Tune the A3 hysteresis/TTT (e.g. 1–2 dB, 100–160 ms) for an earlier handover. The risk is ping-pong, so test with several seeds.
   - Denser gNBs (200 m ISD is large at 28 GHz) or more power.
   - Faster beam tracking than 100 ms for moving UEs.
   - RLC AM for loss-sensitive flows (it would recover the 77 lost packets, at the cost of delay).
7. **Link adaptation** (finding 7: a SYN lost at MCS 22 when the SINR was 12.9 dB → a 3 s TCP stall).
   - More conservative MCS for the first packets / outer-loop link adaptation; HARQ that doesn't give up after one failure.
8. **Simulation methodology** (findings 8, 9):
   - several seeds (`--RngRun`), because the handover time varies ±2 s and the web traffic is random
   - longer runs (≥ 60 s) for web statistics
   - report the 5G-LENA QoS-scheduler assert
   - say that RRC/X2 are ideal (the handover interruption is underestimated)

## 7d. Note on "5G-NSA" (for the scenario description)
- The assignment says 5G-NSA. **Real NSA (EN-DC, option 3x):**
  - an LTE eNB is the master node (control plane, RRC, mobility)
  - the NR gNB is a secondary node that adds user-plane capacity
  - the core is the 4G **EPC**
- **This simulation:**
  - The core is the EPC (`NrPointToPointEpcHelper`: MME, SGW, PGW, GTP-U on S1-U/S5): that's the NSA part.
  - The radio is **NR only**: there is no LTE anchor, the gNB does RRC, RA and handover itself, and there is no dual connectivity.
  - 5G-LENA doesn't model EN-DC, so this is the standard way to simulate "5G NR with an EPC core" in ns-3.
- QoS uses 5G terminology (QoS flows, 5QI) mapped onto EPC bearers (QoS flow ≈ EPS bearer, 5QI ≈ QCI, packet filter ≈ TFT).
- Suggested sentence: "The scenario uses NR gNBs connected to an EPC core (MME/SGW/PGW). This corresponds to the
  NSA core architecture, but the LTE anchor cell of EN-DC is not modelled: the gNBs handle RRC, random access and
  handover themselves."

## 7b. Report checklist (assignment section 2.6 + 2.5), status on 2026-11-27
Done (data + understanding):
- Scenario description, configuration (NR + application parameters), command-line options
- Handover verified in the logs (2.2)
- Voice + web traffic (2.4)
- GBR vs Non-GBR under BWP saturation (A–D, runs/graphs/, findings 1–4 and 10)
- Throughput, latency, loss
- Issues encountered (section 7)
- Control messages and their purpose (6b, finding 11)
- RA time per UE (finding 11)

Partly done:
- "Different sets of parameters": runs/run_params.sh (E–J) is ready but not run yet (the user runs it)
- PCAP analysis: DONE 2026-11-27 (finding 16). Screenshots taken by the user in results/: UDP_conversation.png, TCP_conversation.png, TCP_handshake&Web_download.png, TCP_losses.png (normal run, relative times: 0 = 1.0176 s). The saturated-run screenshots (I/O graph, RTT) were skipped: give the C-vs-A numbers as a table instead
- Moving UE, signal level + SINR vs distance: DONE in code and graph (finding 13, runs/plot_ue6.py).
  The user still has to rerun the normal run so that their own results contain Ue6Measurements.txt
  (runs/results is older and doesn't have it; the current graph comes from Claude's identical test run).
  The same applies to DelayOverTime.txt (graphs 7_*). UPDATE 2026-11-27: the user ran the normal run (results/, 21:30),
  and graphs 6 and 7 were regenerated from the user's own results.

Not done yet:
1. DONE 2026-11-27 (finding 12): App vs RLC vs MAC throughput comparison. Discussed header
   overhead, HARQ retransmissions at MAC, RLC segmentation/concatenation. 
2. DONE 2026-11-27 (finding 14): delay per UE over time, graphs 7_*. Next: REM maps.
3. DONE 2026-11-27 (finding 15): REM maps for the 3 BWPs, graph 8_rem_all_bwps.png. Remaining: nothing required. The user decided (2026-11-27) NOT to run E–J and to skip the presentation for now. The report can start. Optional: Wireshark screenshots (user), UE6 SINR open question, bonus tasks.
4. DONE 2026-11-27: recommendations (section 7c)
5. DONE 2026-11-27: 5G-NSA note (section 7d)
6. A 10-minute presentation is part of the submission
7. Bonus tasks (optional, 2 points each): 1 obstacle + REM, 2 multisector, 3 IPv6, 4 notching, 5 NGMN traffic generator.
   Easiest: 4 or 3

## 8. Open items / possible next steps
- Optional: repeat A–D with several RngRun values to average the handover time and the web results.
- Possible graphs: voice delay/jitter per scenario, UE6 SINR vs time / position, saturating throughput.
- The VS Code debugger: launch.json points to `...-debug`, but the build profile is `default`
  (the binary is `build/scratch/mobile_project/ns3.48-main-default`). Not fixed yet.
- Theory already explained in chat:
  - UMa, LOS, shadowing
  - REM
  - QoS flow ≈ bearer, 5QI ≈ QCI, packet filter ≈ TFT
  - GBR/MBR
  - scheduler types
  - FlowMonitor metrics

## 9. Handoff: writing the report (status 2026-11-27)
**All the analysis the assignment asks for is done** (checklist 7b). The user decided: no extra runs (E–J), no
presentation for now. The next chat is for WRITING THE REPORT from these notes.

### Figure / material inventory
| Figure | File | Use it for |
|---|---|---|
| Network map (NetAnim) | `results/network_architecture_scheme_netanim.png` | Scenario description. gNBs red, voice UEs green, web UEs blue, UE6 orange, remote hosts purple, core grey. NOTE: NetAnim's y axis points DOWN, so the picture is mirrored vertically compared with the REM/plots (y up) |
| Tx/Rx packets per scenario | `runs/graphs/1_tx_rx_packets.png` | Saturation results A–D (loss) |
| Mean delay | `runs/graphs/2_mean_delay.png` | Saturation results |
| Throughput | `runs/graphs/3_throughput.png` | Saturation results |
| Latency distribution vs 5QI PDB | `runs/graphs/4_latency_distribution.png` | GBR vs Non-GBR under saturation (finding 10) |
| Jitter | `runs/graphs/5_jitter.png` | Saturation results |
| Numbers behind graphs 1–5 | `runs/graphs/summary.csv` | Tables |
| UE6 RSRP / SINR / errors vs distance + handover | `runs/graphs/6_ue6_signal_sinr.png` | Moving UE requirement (finding 13) |
| Delay over time, all UEs | `runs/graphs/7_delay_over_time_all.png` | Delay-over-time requirement (finding 14) |
| Delay over time per UE / traffic | `runs/graphs/7_delay_over_time_per_ue.png` | Same, detailed |
| REM, 3 BWPs × SNR/SINR/IPSD | `runs/graphs/8_rem_all_bwps.png` | REM requirement (finding 15) |
| Wireshark: UDP / TCP conversations | `results/UDP_conversation.png`, `results/TCP_conversation.png` | PCAP section (finding 16) |
| Wireshark: TCP handshake + web download (UE5) | `results/TCP_handshake&Web_download.png` | PCAP section |
| Wireshark: dup ACKs + retransmissions | `results/TCP_losses.png` | PCAP section |
| Saturated PCAP numbers (no screenshot) | finding 16 | Table A vs C: offered 153 Mbps vs 78–108 received; RTT 20 ms → 813 ms / 8.6 s; 12 + 2 spurious retx; RTO back-off 3.17/5.38/9.81 s |

Wireshark screenshot times are relative (0 = 1.0176 s of simulation time).

### Suggested report structure (follows assignment 2.6)
1. Introduction / objective
2. Scenario description (topology, NetAnim figure, IP plan, core/EPC, NSA note §7d, command-line parameters)
3. Configuration (NR: band, BWPs/numerologies, power, UMa LOS, antennas, beamforming, handover A3; applications + QoS flows/5QI)
4. Simulation runs (normal run + scenarios A–D, why simTime = 14)
5. Results and analysis:
   - 5.1 network performance (throughput / latency / loss)
   - 5.2 BWP saturation, GBR vs Non-GBR (findings 1–4, 10)
   - 5.3 REM (15)
   - 5.4 moving UE + cell reselection (5, 8, 13)
   - 5.5 App/RLC/MAC throughput (12)
   - 5.6 control messages (6b, 11)
   - 5.7 random access times (11)
   - 5.8 delay over time (14)
   - 5.9 PCAP analysis (16)
6. Issues encountered (§7)
7. Recommendations (§7c)
8. Conclusion
- Careful wording: UE6's edge SINR cause is unresolved (finding 15). Flow 3 / handover-time differences are random effects (findings 7, 8).

### Format decision (discussed 2026-11-27)
- The course example report (`LTE_Simulation_Assignment._examplepdf.pdf`, also in `reference/`) was made with **LaTeX** (pdfTeX, TeX Live 2025).
- Recommendation given: **LaTeX on Overleaf** (no LaTeX installed in WSL; Overleaf needs no install). Reasons:
  - professional typography
  - automatic figure/table numbering and cross-references
  - table of contents / list of figures
  - booktabs tables, `listings` for main.cc snippets, siunitx for units
  - bibliography for the 3GPP specs / ns-3 / 5G-LENA docs
- Plan: Claude writes the .tex section by section in `scratch/mobile_project/report/` (main.tex + sections/ + figures/
  copied from runs/graphs and results/). The user uploads the folder (zip) to Overleaf and compiles there.
- Optional: re-export the matplotlib figures as PDF (vector) for sharper print.

### Workflow decision (2026-11-27)
- Preferred: install TeX Live in WSL so Claude can compile and show the PDF:
  `sudo apt install texlive-latex-recommended texlive-latex-extra texlive-fonts-recommended texlive-science latexmk` (≈1 GB; the user runs it).
- Claude edits the .tex files and compiles with `latexmk -pdf main.tex` in report/, then shows the PDF in the app's side panel.
  Optional: VS Code + the "LaTeX Workshop" extension for a live preview that rebuilds on save.
- Overleaf only at the end (upload the zip) if the user wants to share or polish it there.
  Free Overleaf has no Git sync, so uploading after every change is tedious.
- The user's skills "humanizer" and "watermarks" are installed in their claude.ai account but were NOT enabled in the
  2026-11-27 session (several "humanizer" plugins exist in the directory; no "watermarks" was found).
  In the new chat, check that they're enabled before relying on them.

### Length decision (2026-11-27)
- **Maximum 10 pages.** With about 12 figures available, pick the key ones, use 2-column subfigures and compact tables, and keep the text short.

### Things the next chat should ask the user before writing
- language, length / page limit, format (Word/.docx, LaTeX, Markdown), template from the course
- whether the user wants a full draft or section-by-section help (the user has written texts themselves so far)

### Report progress (2026-11-27)
- **2026-11-28: draft complete. For any further change, read `report/REPORT_HANDOFF.md` first** (file map, figures, conventions, build, open items, starter prompt).
- Answers to the questions above: formal English, LaTeX in the IEEEtran style of the example (twoside), max 10 pages,
  section by section with the PDF shown after each one. Only facts from these notes.
- `report/`: main.tex, sections/*.tex, figures/ (copies of the graphs + `topology.tex`, a TikZ redraw of the NetAnim
  layout), references.bib, IEEEtran.cls/.bst from CTAN (not in the local TeX Live). Build: `latexmk` in report/.
- Done: skeleton + Section I (scenario) + Section II (configuration: Tables II-V, Eq. 1) + III-A (saturation: Table VI, Fig. 2 = two panels of graph 4 clipped with \includegraphics trim) + III-B (PCAP: Fig. 3 = TCP_handshake + TCP_losses screenshots, cropped with trim; conversation screenshots not used, numbers in text) + III-C (REM: Fig. 4 = BWP0 row of graph 8, clipped with trim) + III-D (UE6: Fig. 5 = graph 6 at column width; open SINR question worded as unresolved; seed tests) + III-E (delay over time: Fig. 6 = graph 7_all at column width; could go full width in the final layout pass if space allows) + III-F (layers: Table VII voice DL vs UE6 DL per layer) + III-G (control: Table VIII purpose + counts) + III-H (RA: Table IX per UE) + IV (issues: 5 bold run-in paragraphs) + V (8 numbered recommendations, each pointing to its results subsection) + VI conclusion + introduction. DRAFT COMPLETE: 10 pages (page 10 half used, right column empty). Taken from main.cc, not from these notes (confirm with the user): stationary
  UEs 50 m from their gNB at 0/120/240 deg; UE default route set by the EPC helper and a static default route on each
  remote host; `--remBwpId` default 0.
- Remaining: real names and student IDs (\author and \markboth in main.tex); optional: Fig. 6 full width using the spare half page (check it stays at 10 pages).

