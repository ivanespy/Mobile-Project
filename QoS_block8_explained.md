# QoS in the 5G simulation (block 8 of main.cc)

This text explains every QoS concept used in block 8 of `main.cc`: what it means in a real 5G network (lectures L04–L06), how ns-3 / 5G-LENA implements it, and how to read the results. It ends with the measured results of four simulation runs, the problems found, and ideas for the report.

---

## 1. What "QoS" means

Not all traffic needs the same thing from the network:

| Traffic | What matters most | What it tolerates |
|---|---|---|
| Phone call | **Low and constant delay**. Above ~150 ms one way, a conversation feels broken; jitter makes the audio choppy | A small loss (a few % of lost packets is just a short click) |
| Web browsing | **No loss**: every byte of a page must arrive | Some delay: a page that loads 100 ms later is fine |
| Video stream / mobile UE stream | **Enough throughput**, and low delay for interactive use | Small loss |

**Quality of Service (QoS)** is the set of mechanisms that let the network treat these flows differently. Instead of putting all packets in one queue, the network:

1. **classifies** each packet: decides which service it belongs to (packet filters)
2. **puts it in a separate pipe** with its own QoS parameters (QoS flow / bearer, 5QI)
3. **serves the pipes differently** when it chooses who transmits (the MAC scheduler, and in our scenario also the BWP)

The four metrics used to judge QoS (and printed in block 12) are **throughput, delay, jitter and packet loss** (section 9).

---

## 2. The "pipe": bearer (LTE) and QoS flow (5G)

In **LTE** (lecture L05) the pipe is the **EPS bearer**: a logical connection between the UE and the PGW with one fixed set of QoS parameters. Every packet in a bearer is treated the same.
- **Default bearer:** created when the UE attaches. It is always Non-GBR and carries "everything else".
- **Dedicated bearer:** created later for a service that needs a different treatment (e.g. VoLTE).

In **5G** the pipe is the **QoS flow**, and the class identifier changes its name:

| LTE (L05) | 5G / 5G-LENA | In `main.cc` |
|---|---|---|
| EPS bearer | QoS flow | `NrQosFlow` |
| QCI (QoS Class Identifier) | **5QI** (5G QoS Identifier) | `NrQosFlow::GBR_CONV_VOICE`, ... |
| TFT (Traffic Flow Template) | QoS rule with packet filters | `NrQosRule`, `NrQosRule::PacketFilter` |
| Dedicated bearer activation | Dedicated QoS flow | `nrHelper->ActivateDedicatedQosFlow(...)` |
| GBR / MBR of the bearer | GFBR / MFBR of the flow | `NrGbrQosInformation` (`gbrDl`, `mbrDl`, ...) |

Our scenario is **NSA-like**: the radio is 5G NR, but the core is the LTE EPC (SGW, PGW, MME). That is why the code mixes 5G names (5QI, QoS flow) with the LTE core. Conceptually you can say "QoS flow = bearer" in the report.

**Inside the network each QoS flow becomes:**
- a **GTP-U tunnel** between PGW/SGW and gNB (S1-U), with its own tunnel ID (TEID)
- a **radio bearer (DRB)** between the gNB and the UE
- an **RLC entity** and a **logical channel** in the gNB and the UE, with its **own buffer**

That separate buffer is what makes QoS possible: the scheduler can see "UE0 has 200 B of voice waiting" separately from "UE2 has 50 kB of web data waiting".

**In the code:** every UE gets a default flow (5QI 9) automatically when it attaches. Block 8 then adds one **dedicated flow** per service and UE:

| UE | Dedicated flow(s) |
|---|---|
| UE0, UE1 | voice, 5QI 1 (GBR) |
| UE2, UE3, UE4, UE5 | web, 5QI 8 (Non-GBR); also the saturating UDP when `--satRate > 0` |
| UE6 | mobile stream, 5QI 80 (Non-GBR) |

---

## 3. The 5QI: the QoS "class"

A 5QI is a number that stands for a **standardised set of QoS characteristics** (3GPP TS 23.501, table 5.7.4-1). The flow does not carry all the parameters, only the number; every node knows what that number means. 5G-LENA uses the Release 19 table (`contrib/nr/model/nr-qos-flow.cc`). The four 5QIs in our scenario:

| 5QI | Name in code | Resource type | Priority level | Packet Delay Budget | Packet Error Rate | Typical service | Used for |
|---|---|---|---|---|---|---|---|
| **1** | `GBR_CONV_VOICE` | **GBR** | 20 | 100 ms | 10⁻² | Conversational voice | Phone call UE0↔UE1 |
| **8** | `NGBR_VIDEO_TCP_PREMIUM` | Non-GBR | 80 | 300 ms | 10⁻⁶ | TCP: web, e-mail, video (premium users) | Web UE2–UE5 (and the saturating load) |
| **80** | `NGBR_LOW_LAT_EMBB` | Non-GBR | 68 | 10 ms | 10⁻⁶ | Low latency eMBB, AR (5G only) | Stream to mobile UE6 |
| 9 | `NGBR_VIDEO_TCP_DEFAULT` | Non-GBR | 90 | 300 ms | 10⁻⁶ | Default flow, best effort | Everything not matched by a filter |

What each column means:

- **Resource type, GBR or Non-GBR:** whether the flow has a guaranteed bit rate (section 4).
- **Priority level:** a **lower number means a more important flow**. Voice (20) is more important than the mobile stream (68), which is more important than web (80) and the default flow (90). The QoS scheduler uses this number directly (section 7).
- **Packet Delay Budget (PDB):** the maximum delay the packet should suffer between the UE and the core (N6/SGi side). It is a target that the scheduler tries to meet, not a promise. For voice it is 100 ms, so 16 ms of measured delay is very good.
- **Packet Error Rate (PER):** the maximum share of packets that may be lost (not delivered by the radio link layers). Voice allows 1 % (10⁻²), because a lost voice packet is just a tiny gap and retransmitting it would arrive too late. TCP traffic wants 10⁻⁶, because TCP reacts to every loss by slowing down.

> Why 5QI 8 and not 9 for web? 9 is the usual default. Using 8 for the web makes it a dedicated flow that is clearly different from the default one in the results, and it is the 5QI that the BWP manager maps to `bwpWeb`. 5QI 80 is a 5G-only class, used here to show a 5G "low latency eMBB" service on the 240 kHz BWP.

---

## 4. GBR, Non-GBR, GBR and MBR values

**GBR flow (Guaranteed Bit Rate):** the network reserves resources so that the flow can always reach a minimum rate. It is meant for real-time services with a steady rate (voice, conversational video). In a real network:
- **Admission control** refuses a new GBR flow if there are not enough resources.
- Once admitted, the flow gets its rate even when the cell is congested.

**Non-GBR flow:** no rate is reserved. It gets whatever is left, shared according to priority and scheduler. When the cell is full, Non-GBR flows slow down. Under **TCP** that means lower throughput; under **UDP**, which does not slow down, it means queues, delay and loss.

The voice flow in the code:

```cpp
gbr.gbrDl = gbr.gbrUl = 100000;  // GBR: 100 kbit/s guaranteed in each direction
gbr.mbrDl = gbr.mbrUl = 200000;  // MBR: at most 200 kbit/s
```

- **GBR (GFBR in 5G):** the minimum rate the network commits to.
- **MBR (MFBR in 5G):** the maximum rate the flow may use. Above it, the traffic can be dropped or delayed. It prevents a GBR flow from taking everything.
- **Why 100 kbit/s:** the call really uses **80 kbit/s** at IP level:
  - payload 172 B (160 B of G.711 voice + 12 B RTP header)
  - plus 8 B UDP and 20 B IPv4 = **200 B**
  - × 50 packets/s × 8 bit = **80 kbit/s**

  So 100 kbit/s covers it with 25 % margin. This is the 0.080 Mbps you see in the results.

**How 5G-LENA implements GBR (important for interpreting results):**
- ns-3 has **no admission control**: every GBR flow is accepted.
- The GBR value is **not a hard reservation of resource blocks**. It is used by the **QoS scheduler** (`--scheduler=Qos`), which:
  1. gives each UE a weight that includes the **priority** of its flows (section 7)
  2. inside one UE, serves the GBR logical channels **first**, up to their guaranteed rate
- With the **PF, RR or MR schedulers** (the default is PF), the 5QI, priority and GBR values are **ignored**. Then the only thing that protects voice is the **BWP mapping** (section 6).

You can write this in the report: GBR is signalled correctly, but its effect depends on the scheduler.

---

## 5. Packet filters: how a packet finds its flow

A **QoS rule** (`NrQosRule`, the 5G version of the TFT) is a list of **packet filters**. A filter describes packets by their IP header fields:
- remote and local IP address, with mask
- remote and local port range
- protocol, type of service (ToS)
- **direction**: uplink, downlink or both

**Who checks the filters:**
- **Downlink:** the **PGW** checks every packet that arrives from the Internet (or from another UE) against the rules of the destination UE. It sends the packet into the GTP tunnel of the first flow that matches.
- **Uplink:** the **UE** checks its own outgoing packets the same way before sending them on the radio.
- A packet that matches **no** filter goes to the **default flow** (5QI 9).

**"Local" and "remote"** are always seen from the **UE**:
- **local** = the UE's side (its IP and port)
- **remote** = the other end (remote host or the other UE)

In this code the filters only set ports, and the direction stays at the default **bidirectional**.

| Filter in the code | Which packets it catches |
|---|---|
| Voice `dl.localPort = 5004` | Packets **arriving** at the UE's port 5004: the voice it **receives** (DL) |
| Voice `ul.remotePort = 5004` | Packets the UE **sends** to port 5004 of the other UE: the voice it **sends** (UL) |
| Web `http.remotePort = 80` | Everything exchanged with port 80 of the server: requests and TCP ACKs (UL) **and** the pages (DL). One filter is enough, because the UE's own port is random (49153, ...) and only the server's port 80 is fixed |
| Saturation `sat.localPort = 4000` | Packets arriving at the UE's port 4000. Added to the **web rule**, so it travels in the **same 5QI 8 flow** as the web |
| Mobile `dl.localPort = 6000` | Packets arriving at UE6's port 6000 |

**Why the phone call needs two filters per UE and a flow on both UEs.** The call goes **UE0 → gNB0 → SGW/PGW → gNB1 → UE1**: there is no direct radio link between UEs, and the PGW "hairpins" the packet back down. Each packet crosses **two radio links**:
- **the uplink of the sender:** protected by the sender's `ul` filter
- **the downlink of the receiver:** protected by the receiver's `dl` filter

---

## 6. From QoS flow to BWP: the strongest protection in this scenario

In block 5 the **BWP manager** maps each 5QI to a bandwidth part:

```
5QI 1  (GBR_CONV_VOICE)          -> bwpVoice  = BWP0  (27.9 GHz, numerology 2, 60 kHz,  slot 0.25 ms)
5QI 8  (NGBR_VIDEO_TCP_PREMIUM)  -> bwpWeb    = BWP1  (28.0 GHz, numerology 3, 120 kHz, slot 0.125 ms)
5QI 80 (NGBR_LOW_LAT_EMBB)       -> bwpMobile = BWP2  (28.1 GHz, numerology 4, 240 kHz, slot 0.0625 ms)
```

Each BWP is **its own 100 MHz of spectrum with its own PHY and its own MAC scheduler**. So with the default settings, voice, web and the mobile stream **never compete for the same resource blocks**. Even if the web BWP is completely full, the voice BWP is untouched. This is **QoS by resource partitioning** (similar to network slicing), and it works with *any* scheduler.

- **Default settings:** each service has its own BWP, so congestion stays inside one BWP.
- **`--bwpWeb=0`:** web (and the saturating load) move to BWP0, **together with voice**. Now voice and web compete, and the result depends on the scheduler:
  - **`--scheduler=Qos`:** voice has higher priority and is GBR, so it should keep about 80 kbit/s and low delay. Web and the saturating UDP suffer.
  - **`--scheduler=PF` / `RR`:** voice is treated like any other UE, so it can also see more delay and loss when the BWP is overloaded.

That comparison is exactly the task 2.5 question: *saturate the BWP and compare how GBR and Non-GBR QoS flows are influenced.*

**Why the numerology matters for QoS:** the higher the numerology, the shorter the slot, and the more often the gNB can schedule a packet. That gives lower radio latency:
- 0.25 ms slots on BWP0
- 0.125 ms on BWP1
- 0.0625 ms on BWP2

That is why the low-latency 5QI 80 is placed on the 240 kHz BWP. The price is fewer PRBs per 100 MHz: 138, 69 and 34 respectively, each one wider.

---

## 7. The MAC scheduler: who transmits in each slot

Every slot, the gNB scheduler of each BWP decides which UEs get which resource blocks (in OFDMA: groups of PRBs, called RBGs). Options in `--scheduler`:

| Scheduler | Rule | Uses 5QI/priority? | Effect |
|---|---|---|---|
| **RR** (Round Robin) | UEs take turns | No | Fair in time; ignores channel quality, so lower total throughput |
| **PF** (Proportional Fair, default) | Serve the UE with the highest *instantaneous rate / average rate it has received* | No | Balance between throughput and fairness: a UE that got little recently gets a boost |
| **MR** (Max Rate) | Serve the UE with the best channel | No | Maximum cell throughput; UEs at the cell edge can starve |
| **Qos** | PF metric **× (100 − priority)**, plus GBR first inside each UE | **Yes** | Important flows are served first |

The QoS scheduler weight in 5G-LENA (`nr-mac-scheduler-ue-info-qos.h`) is, for each active flow of a UE:

```
weight = (100 − priority) × potentialThroughput^α / averageThroughput
```

So the **(100 − priority)** factor is:

| Flow | 5QI | Priority | Factor |
|---|---|---|---|
| Voice | 1 | 20 | **80** |
| Mobile stream | 80 | 68 | **32** |
| Web and saturation | 8 | 80 | **20** |
| Default | 9 | 90 | **10** |

A voice UE therefore weighs **4×** more than a web UE with the same channel and history. It is a strong preference, not an absolute one: a web UE that has received nothing for a long time can still win a slot. Inside one UE, the logical channels with GBR get their guaranteed bytes before the others.

---

## 8. The applications: what the traffic looks like

The QoS flow only treats packets. The **application** decides what the packets are.

### UDP vs TCP
| | **UDP** (voice, saturation, mobile stream) | **TCP** (web) |
|---|---|---|
| Connection | No connection, no acknowledgements | Connection (3-way handshake), ACKs |
| Lost packets | Lost forever; counted as loss | **Retransmitted**: in the end the page arrives complete |
| Congestion | Keeps sending at the same rate, so queues grow and packets are dropped | **Slows down** (congestion control), so throughput drops instead of loss |
| Good for | Real-time media (late is as bad as lost) | Data that must be complete |

This explains a typical result pattern: **under congestion, UDP flows show loss and delay, TCP flows show lower throughput and higher delay but little loss**.

### CBR: constant bit rate (`UdpClient` → `UdpServer`)

`UdpClient` sends a packet of `PacketSize` bytes every `Interval`. It writes a sequence number and timestamp in each packet (12-byte header). `UdpServer` only receives and counts: it does not answer.

| Service | Packet size | Interval | Rate at IP level |
|---|---|---|---|
| Voice (each direction) | 172 B | 20 ms | 80 kbit/s |
| Mobile stream | 1000 B | 4 ms | 2.056 Mbit/s |
| Saturation | 1400 B | computed from `satRate` (150 Mbps → 1 packet every ~75 µs) | ≈ satRate |

`MaxPackets = 0xFFFFFFFF` (≈ 4 billion) just means "no limit, send until stopped".

### 3GPP HTTP model (`ThreeGppHttpClient` ↔ `ThreeGppHttpServer`)

This is the standard 3GPP/NGMN model of a **person browsing the web**. Each client repeats:
1. **Open a TCP connection** to the server and request the **main object** (the HTML page). Its size is random (truncated log-normal, mean ≈ 10.7 kB).
2. **Parsing time** (random, mean ≈ 0.13 s), then request the **embedded objects** (images, scripts):
   - how many is random (Pareto, mean ≈ 5.6)
   - their sizes are random (mean ≈ 7.8 kB)
3. **Reading time:** the user reads the page. Exponential, **mean ≈ 30 s**. Then the next click.

So web traffic is **bursty**: a short burst of a few tens of kB, then a long silence. In a 15 s simulation each UE loads only **one or a few pages**.

That is why the web throughput values in the results are tiny (0.004–0.2 Mbps). This is **not** a sign of a bad network; the user is simply reading. Do not use web throughput to judge capacity. Use **delay** (page download time) and loss for the web, and the **saturating UDP** flow for capacity.

`SetMtuSize(1460)` sets the size of the TCP segments the server sends: 1460 B of data + 20 B TCP + 20 B IP = the classic 1500 B Ethernet MTU.

### Start and stop times
- **All applications start at 1 s.** The attach procedures (random access, RRC connection, default and dedicated flow set-up) are finished by then. A packet sent before its flow exists would be lost or go into the wrong flow.
- **Senders stop at simTime − 0.2 s, receivers at simTime.** The last packets still in flight have 0.2 s to arrive, so FlowMonitor does not count them as lost.

---

## 9. The metrics in the results (block 12 and `flowmon.xml`)

**FlowMonitor** follows every **IP flow**, defined by its 5-tuple: source IP, destination IP, source port, destination port, protocol. **One direction = one flow**:
- The phone call appears as **2 flows**: UE0→UE1 and UE1→UE0.
- Each web UE appears as **2 flows**: UE→server (requests, ACKs) and server→UE (pages).

So a FlowMonitor "flow" is not the same thing as a QoS flow. One QoS flow (e.g. the web flow of UE2) carries both of its FlowMonitor flows.

| Metric | Formula in block 12 | Meaning | What influences it |
|---|---|---|---|
| **Throughput** [Mbps] | received bytes × 8 / (last Rx − first Tx) | Rate actually delivered, including IP/UDP/TCP headers | For CBR: equals the sending rate unless there is loss. For HTTP: user behaviour (reading time) |
| **Mean delay** [ms] | sum of one-way delays / received packets | Average time from sending app to receiving app (IP level) | Fixed parts: SGi link 5 ms (remote hosts only), radio slot length, UL access procedure. Variable parts: queues in the RLC buffer (congestion), HARQ retransmissions, handover |
| **Mean jitter** [ms] | sum of \|delay(n) − delay(n−1)\| / (received − 1) | How much the delay changes between consecutive packets | Queues, retransmissions, handover. Important for voice (needs a jitter buffer) |
| **Packet loss** [%] | (Tx − Rx) / Tx × 100 | Share of packets that never arrived | Buffer overflow under congestion, radio errors after max HARQ/RLC retries, handover, packets still in flight at the end |

**Where the delay comes from in this scenario:**
- **SGi links: 5 ms.** Only traffic to/from the remote hosts crosses them. The core links (S1-U, S5, X2) have 0 delay in 5G-LENA by default.
- **Downlink radio: a fraction of a millisecond to ~1 ms.** The gNB already has the packet and schedules it in the next slots.
- **Uplink radio: several ms.** The UE must first ask for resources:
  1. Scheduling Request (SR) on the control channel
  2. the gNB answers with a grant
  3. the UE sends a Buffer Status Report (BSR) and the data

  This request–grant cycle makes **uplink delay clearly higher than downlink delay**, and it is visible in the results.

---

## 10. Worked example: the reference run (A)

All the numbers below come from the runs in `runs/`, made with `runs/run_all.sh` (14 s each, `--netanim=0`). They include the BWP-switch fix of section 12 and the shifted coordinates. Run A is the default configuration:
- PF scheduler
- no saturating load
- voice on BWP0, web on BWP1, UE6 on BWP2

| Service | Direction | Tx / Rx pkts | Throughput | Mean delay (max) | Jitter | Loss |
|---|---|---|---|---|---|---|
| Voice UE0→UE1 | UL+DL | 640 / 640 | 0.080 Mbps | 16.1 ms (16.3) | ~0 ms | 0 % |
| Voice UE1→UE0 | UL+DL | 640 / 640 | 0.080 Mbps | 17.3 ms (17.3) | ~0 ms | 0 % |
| Mobile stream RH0→UE6 | DL | 3200 / 3122 | 2.006 Mbps | 17.9 ms (201 ms) | 1.4 ms | 2.4 % |
| Web server→UE | DL | 4–277 pkts | 0.000–0.234 Mbps | 5.5–7.4 ms | ~0–0.8 ms | 0–1.8 % |
| Web UE→server | UL | 7–167 pkts | ≈ 0 Mbps | 9.5–26.6 ms | 3–29 ms | 0 % (one flow 1/7) |

How to interpret it:

**Voice.**
- **Count:** 640 packets = 50 packets/s × 12.8 s (the apps run from 1 s to 13.8 s), all delivered.
- **Throughput:** 80 kbit/s, exactly the codec rate with headers.
- **Delay:** ~16–17 ms, far below the 100 ms PDB of 5QI 1. The call crosses one uplink and one downlink radio link and no SGi link, so most of the delay is the uplink request–grant cycle.
- **Jitter:** zero. BWP0 only carries voice, so there is no queue.

**Mobile stream (UE6).** It receives 2.0 Mbps with 2.4 % loss. The maximum delay of 201 ms, against a 17.9 ms mean, is the **handover** at 6.66 s:
- packets wait while UE6 does random access to gNB1
- they are forwarded over X2, and a few are lost

The service continues after the handover.

**Web, downlink.** 5.5–7.4 ms = the 5 ms SGi link + about 1 ms of radio.

**Web, uplink.** 9.5–26.6 ms, because of the uplink access, and with more jitter because the requests and ACKs are irregular.

**Web throughput.** Small because of the HTTP reading time (section 8), not because of the network.

**"14 % loss" in one web flow.** It is 1 packet out of 7. Always look at the packet count as well as the percentage.

**Conclusion.** Without congestion every flow is well within its 5QI targets. The only degradation is the short one caused by the handover.

---

## 11. The saturation experiment: measured results

`--satRate=150Mbps` adds a 150 Mbps UDP downlink stream to each of the 4 web UEs, inside the web QoS flow (5QI 8). That is 300 Mbps per cell, more than one 100 MHz BWP can carry here.

| Run | Command (plus `--simTime=14 --netanim=0`) | What it tests |
|---|---|---|
| A | (defaults) | Reference |
| B | `--satRate=150Mbps` | Saturate the **web BWP (BWP1)**, voice alone on BWP0 |
| C | `--bwpWeb=0 --satRate=150Mbps --scheduler=PF` | Web + saturation **on the voice BWP (BWP0)**, PF scheduler |
| D | `--bwpWeb=0 --satRate=150Mbps --scheduler=Qos` | Same as C with the **QoS scheduler** |

### Voice (GBR, 5QI 1)

| Run | Delay UE0→UE1 / UE1→UE0 | Max delay | Jitter | Loss | Throughput |
|---|---|---|---|---|---|
| A | 16.1 / 17.3 ms | 16.3 / 17.3 ms | ~0 | 0 / 0 % | 80 kbit/s |
| B | 16.1 / 17.3 ms | 16.3 / 17.3 ms | ~0 | 0 / 0 % | 80 kbit/s |
| C (PF) | 17.5 / 20.0 ms | **117 / 118 ms** | 1.4 / 2.4 ms | 0.16 / 0.31 % | 80 kbit/s |
| D (Qos) | 16.8 / 20.8 ms | 20 / 119 ms | 0.8 / 3.0 ms | 0 / 0.63 % | 80 kbit/s |

### Saturating UDP and web (Non-GBR, 5QI 8)

| Run | Saturating UDP received (of 150 Mbps sent) | Saturating UDP loss | Saturating UDP delay | Web DL delay |
|---|---|---|---|---|
| A | (none) | (none) | (none) | 5.5–7.4 ms |
| B | 78–137 Mbps | 10–48 % | 174–300 ms | 13–257 ms |
| C (PF) | 79–108 Mbps | 28–48 % | 223–391 ms | 194–420 ms |
| D (Qos) | 80–109 Mbps | 28–47 % | 222–388 ms | 221–409 ms |

### Mobile UE6 (Non-GBR, 5QI 80, BWP2)

| Run | Loss | Mean delay | Handover |
|---|---|---|---|
| A | 2.4 % | 17.9 ms | at 6.66 s |
| B | 1.8 % | 17.0 ms | at 9.66 s |
| C | 0.8 % | 8.5 ms | at 9.86 s |
| D | 0.8 % | 8.5 ms | at 9.86 s |

### How to interpret it

**1. BWP isolation works (A vs B).**
- **Saturated flows in B:** the saturating UDP gets only 78–137 Mbps of the 150 Mbps sent per UE, loses 10–48 % and waits 174–300 ms in the full RLC buffers.
- **Web in B:** its downlink delay rises from ~6 ms to up to 257 ms, and TCP loses segments that it has to retransmit.
- **Voice in B:** identical to A, down to the decimal. Voice is on BWP0, which is a separate 100 MHz with its own scheduler, so congestion on BWP1 cannot reach it.
- **Conclusion:** QoS by resource partitioning (BWP per 5QI) protects the GBR flow completely.

**2. Sharing the BWP hurts voice, but through interference, not scheduling (B vs C).**
When web and saturation move to BWP0, voice becomes slightly worse:
- delay rises by 1–3 ms
- jitter appears (1–2 ms)
- a few packets are lost (0.2–0.3 %)
- the **maximum delay reaches ~117 ms**, above the 100 ms PDB of 5QI 1, for a few packets

The PHY trace (`RxPacketTrace.txt`) shows why:
- **SINR:** the voice downlink SINR drops from 36–51 dB (run A) to about 13.7 dB. Both gNBs now transmit at full power on BWP0 all the time, so each cell interferes with the other's voice UE.
- **First-attempt failures:** up to 52 % of voice transport blocks fail and need a **HARQ retransmission**. Each retransmission adds delay, which explains the jitter, the occasional long delays and the few losses.

The call itself (80 kbit/s) needs almost no resources, so it is not starved.

**3. The QoS scheduler changes little here (C vs D).** Voice in D is about the same as in C:
- **UE0→UE1:** a little better (no loss, max delay 20 ms instead of 117 ms)
- **UE1→UE0:** a little worse

The Non-GBR flows are practically identical. There are two reasons:
- **PF already serves voice first.** It ranks UEs by *current rate / average rate*, and the voice UE's average rate is tiny, so it wins whenever it has a packet. The QoS scheduler's extra priority factor (80 vs 20) has nothing left to improve.
- **The cause is interference.** The degradation comes from inter-cell interference and HARQ (point 2), which no scheduler in the serving cell can remove.

A QoS scheduler would make a visible difference when the GBR flow itself needs a large share of the resources (e.g. a high-rate GBR video), or when several flows of the same UE compete.

**4. GBR vs Non-GBR under saturation (the task 2.5 question).**
- **Non-GBR (web, saturating UDP):**
  - the UDP flows lose 10–48 % and their delay rises to hundreds of ms
  - TCP web pages take 200–400 ms per segment instead of ~6 ms
- **GBR (voice):** keeps its 80 kbit/s with at most 0.6 % loss (within the 10⁻² PER of 5QI 1) and a mean delay of ~17–21 ms. Only a few packets exceed the 100 ms PDB, and only when the BWP is shared.

So the GBR flow is protected and the Non-GBR flows absorb the congestion.

**5. Mobile UE6 is not affected by the saturation.** It has BWP2 to itself, so it does as well as or better than in A.

The handover time changed between runs (6.66 s in A, 9.66–9.86 s in the saturated runs). UE6 also had fewer losses in C and D. The handover timing depends on the RSRP measurements and their filtering, and it was not investigated further. Mention it as an observation, not a conclusion.

---

## 12. Issues found during the simulations (for "issues encountered" in the report)

1. **Same-cell BWP switching overrode the QoS→BWP mapping.**
   - **What happens:** 5G-LENA (nr v5.1) lets a UE move its *primary BWP* to the BWP where it measures the strongest RSRP, with a 3 dB hysteresis. The gNB then sends *all* that UE's downlink on that BWP, ignoring the 5QI mapping of the BWP manager.
   - **How it showed up:** in the first runs the voice downlink was on BWP1 and the web and UE6 downlink on BWP2 (seen from the `bwpId` and the slot numbers in `RxPacketTrace.txt`), while the uplink followed the configured mapping. As a result UE6's stream was hit by the web saturation, and the "isolation" results were wrong.
   - **Fix (block 3 of `main.cc`):**
     ```cpp
     Config::SetDefault("ns3::NrUeRrc::BwpSwitchHysteresis", DoubleValue(1000.0));
     ```
     Every flow now stays on the BWP of its 5QI. `results/flowmon.xml` from Nov 22 was produced *before* this fix; use the runs in `runs/`.
2. **The 5G-LENA QoS scheduler aborts under saturation.**
   - **What happens:** `NrMacSchedulerOfdmaQos` stops with `NS_ASSERT failed, cond="weight > 0"`. Under heavy load, a UE with a low MCS can be left with too few resource blocks to carry any data, so its weight is 0, and the library's sanity check aborts the simulation.
   - **When:** with the fixed BWP mapping, run D aborted at 14.36 s.
   - **Workaround:** all four runs use `--simTime=14`. The simulation is deterministic, so a 14 s run is identical to the 15 s run up to that point.

---

## 13. Short definitions (glossary)

| Term | Meaning |
|---|---|
| **QoS** | Quality of Service: treating different traffic differently to meet its needs |
| **QoS flow / bearer** | Logical pipe between UE and core (PGW/UPF) with one set of QoS parameters |
| **Default flow / bearer** | Created at attach, Non-GBR (5QI 9), carries all unmatched traffic |
| **Dedicated flow / bearer** | Created for a specific service with its own QoS (here by `ActivateDedicatedQosFlow`) |
| **5QI / QCI** | Number identifying a standard set of QoS characteristics |
| **GBR / Non-GBR** | With / without a guaranteed bit rate |
| **GBR (GFBR), MBR (MFBR)** | Guaranteed (minimum) and maximum bit rate of a GBR flow |
| **Priority level** | Lower number = served first by a QoS-aware scheduler |
| **PDB** | Packet Delay Budget: target maximum delay UE ↔ core |
| **PER** | Packet Error Rate: target maximum share of lost packets |
| **Packet filter / QoS rule / TFT** | Rules (IP, ports, protocol, direction) that put each packet into the right flow |
| **Local / remote** (in a filter) | UE side / other side |
| **GTP-U tunnel** | Tunnel in the core (S1-U, S5) that carries the packets of one bearer |
| **DRB, RLC entity, logical channel** | Radio-side version of the flow, with its own buffer at the gNB/UE |
| **BWP manager** | Maps each 5QI to a bandwidth part |
| **MAC scheduler** | Decides, each slot, which UE uses which resource blocks |
| **SR / BSR / grant** | Uplink access: the UE asks for resources (SR), reports how much data it has (BSR), and the gNB answers with a grant |
| **HARQ** | Fast retransmission at MAC/PHY level when a transport block is received with errors |
| **CBR** | Constant Bit Rate traffic: same packet size, same interval |
| **3GPP HTTP model** | Statistical model of web browsing: main object, embedded objects, reading time |
| **FlowMonitor flow** | One direction of one IP 5-tuple; not the same as a QoS flow |

---

## 14. Sentences you can adapt for the report

- "Each service is carried in a dedicated QoS flow, the 5G equivalent of an EPS dedicated bearer, created with `ActivateDedicatedQosFlow`. Packet filters based on the transport port act as the TFT and classify the packets at the PGW (downlink) and at the UE (uplink)."
- "The phone call uses 5QI 1 (GBR conversational voice, priority 20, PDB 100 ms, PER 10⁻²) with a guaranteed bit rate of 100 kbit/s per direction. That is above the 80 kbit/s generated by the G.711-like CBR source (172 B every 20 ms + UDP/IP headers)."
- "Web browsing uses the 3GPP HTTP traffic model over TCP in a Non-GBR flow with 5QI 8 (priority 80, PDB 300 ms). Because of the reading time of the model, its average throughput is low and bursty, so its quality is judged by delay and loss rather than throughput."
- "The BWP manager maps voice, web and the mobile stream to three different BWPs, so congestion in one BWP does not affect the others. To compare GBR and Non-GBR under congestion, the web flows were moved to the voice BWP (`--bwpWeb=0`) and saturated with an extra UDP load, using the PF and the QoS schedulers."
- "In the reference run, the voice flows achieved 80 kbit/s with 0 % loss and 16–17 ms one-way delay, well below the 100 ms PDB of 5QI 1. The mobile UE stream showed a 2.4 % loss and a maximum delay of 201 ms around the handover at 6.66 s, caused by the X2 forwarding and the random access to the target cell."
- "Saturating the web BWP did not affect the voice call at all: delay, jitter and loss were identical to the reference run, while the saturating Non-GBR flows lost 10–48 % of their packets with 170–300 ms delay. This shows the isolation obtained by mapping each 5QI to its own BWP."
- "When the web traffic was moved to the voice BWP, the voice flow was still delivered at 80 kbit/s with at most 0.6 % loss, but its downlink SINR dropped from about 36–51 dB to 13.7 dB because of the interference from the fully loaded neighbouring cell. The resulting HARQ retransmissions added jitter and some packets exceeded the 100 ms PDB. The QoS scheduler gave only a small improvement over PF, because PF already favours the low-rate voice UE."
- "The uplink delay is higher than the downlink delay because, in the uplink, the UE first has to send a scheduling request and wait for a grant before transmitting."
