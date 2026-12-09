# Assignment 04 – 5G NR Simulation in ns-3: speaker notes

Target length: **about 11–12 minutes** (10–12 minutes). Speaking speed assumed: about 130 words per minute.
Each slide has: the time, the speaker, the **key message** (the one thing the audience must remember),
the spoken script, and the transition to the next slide.

The script is a guide, not a text to read word by word. Look at the slide while you say the numbers.

## Structure and timing

| Page | Slide | Speaker | Time | Elapsed |
|---|---|---|---|---|
| 1 | Title | Lara | 0:25 | 0:25 |
| 2–3 | Scenario (divider + slide) | Lara | 1:10 | 1:35 |
| 4 | NR configuration | Lara | 1:00 | 2:35 |
| 5 | Traffic and QoS flows | Lara | 0:55 | 3:30 |
| 6–7 | BWP saturation (divider) + scenarios A–D | Iván | 1:00 | 4:30 |
| 8 | GBR vs. Non-GBR | Iván | 1:25 | 5:55 |
| 9 | PCAP: handshake and download | Iván | 0:45 | 6:40 |
| 10 | PCAP: TCP losses | Iván | 0:50 | 7:30 |
| 11–12 | Radio environment (divider) + maps | Javier | 0:45 | 8:15 |
| 13 | Mobile UE6 | Javier | 1:10 | 9:25 |
| 14 | Delay over time | Javier | 0:40 | 10:05 |
| 15 | Also analysed | Javier | 0:25 | 10:30 |
| 16–17 | Conclusions (divider) + issues and recommendations | Javier | 0:55 | 11:25 |
| 18 | Conclusions | Iván | 0:35 | 12:00 |

The times are estimated from the word count of the script at a calm 130 words per minute (about
11.5 minutes in total, about 10.5 at a normal speaking speed), plus a few seconds per slide change.

Split by section:

| Speaker | Part | Pages | Time |
|---|---|---|---|
| **Lara** | Opening and Scenario (scenario, NR configuration, traffic flows) | 1–5 | about 3:30 |
| **Iván** | BWP saturation and QoS (scenarios A–D, latency, both PCAP slides) | 6–10 | about 4:00 |
| **Javier** | Radio environment and mobility (REM, UE6, delay over time, also analysed), issues and recommendations | 11–17 | about 3:55 |
| **Iván** | Final conclusions | 18 | about 0:35 |

In total: Lara about 3:30, Iván about 4:35, Javier about 3:55.

Divider pages: just say the section name and click on.

**If you run long:** shorten slides 9 and 10 to their bullets (saves about 40 s) and read slide 4 as
"three BWPs of 100 MHz with numerologies 2, 3 and 4" without the table details (saves about 20 s).

---

## Page 1 – Title (Lara, 0:25)

**Key message:** who we are and what the project is.

> Good morning. I am Lara Cólogan, and with my colleagues Iván Espiau and Javier Villanueva we present Assignment 4:
> a 5G NR network simulated in ns-3 with the 5G-LENA module. We will show the scenario, a saturation
> test of the bandwidth parts, the radio environment and the mobile user, and our conclusions.

---

## Pages 2–3 – Scenario (Lara, 1:10)

**Key message:** two cells, seven users, an EPC core, and every packet goes through the PGW.

> The network has two gNBs at 28 GHz, 200 metres apart, an EPC core, and two remote hosts on the
> Internet side, RH0 and RH1.
>
> The assignment asks for 5G non-standalone. We keep the NSA core, the 4G EPC, but the radio is NR only:
> 5G-LENA does not model the LTE anchor cell, so the gNBs handle the connection and the handover themselves.
>
> There are seven UEs. UE0 and UE1, in different cells, have a voice call. UE2 to UE5 browse the web.
> UE6, in orange, drives from cell 1 to cell 2 at 10 metres per second, so it has to hand over.
>
> The PGW gives every UE its address: UE i gets 7.0.0.(i+2). The remote hosts are 10.1.0.2 and 10.2.0.2.
> All user traffic crosses the PGW, even the voice call between two UEs, and UE6 keeps the same IP
> address after the handover.

**Transition:** "Now, how is the radio configured?"

---

## Page 4 – NR configuration (Lara, 1:00)

**Key message:** one 100 MHz BWP per service, each with its own numerology.

> The 28 GHz carrier is split into three bandwidth parts of 100 MHz each, with numerologies 2, 3 and 4.
> A higher numerology means wider subcarriers and shorter slots: from 0.25 ms on BWP0 down to 0.0625 ms
> on BWP2, so the gNB can schedule more often, but it has fewer resource blocks in the same 100 MHz.
> Voice uses BWP0, web BWP1, and the mobile UE6 stream BWP2, the one with the shortest slots.
>
> Each gNB transmits 35 dBm, the channel is the 3GPP urban macro model in line of sight, and the
> scheduler is proportional fair. The handover uses the A3 event: the neighbour must be 3 dB stronger
> for 256 ms. All the main parameters can be changed from the command line, shown at the bottom.

**Transition:** "These BWPs carry four kinds of traffic."

---

## Page 5 – Traffic and QoS flows (Lara, 0:55)

**Key message:** each service is its own QoS flow on its own BWP; the saturating load shares the web flow.

> The voice call is a UDP stream of 80 kilobits per second in each direction, and it is the only
> guaranteed-bit-rate flow. The web users run the 3GPP HTTP model over TCP: two of them browse from RH0
> and two from RH1. UE6 receives a 2 megabit per second UDP stream from RH0.
>
> Each service has its own QoS flow, recognised by its ports, and each flow is sent on its own BWP.
> For the saturation test we add a fourth load: 150 megabits per second of UDP to each web UE. It belongs
> to the web flow, so web packets wait behind it in the same queue. Keep that in mind for the next part.

**Transition:** "Iván will now show what happens when we saturate a BWP."

---

## Pages 6–7 – Scenarios A–D (Iván, 1:00)

**Key message:** four scenarios, from no load to a fully saturated voice BWP.

> The assignment asks us to saturate a BWP and compare guaranteed and non-guaranteed flows. We ran four
> scenarios of 14 seconds. A is the reference, without saturation. In B, four streams of 150 megabits per
> second saturate the web BWP. In C, the web and the saturating traffic move to the voice BWP, with the
> proportional fair scheduler. D is the same as C, but with the QoS scheduler.
>
> In the table: the voice delay stays between 17 and 21 milliseconds in all four scenarios. The web
> downlink goes from a median of 6.5 milliseconds to 380, and in C and D about half of the web packets
> arrive after their 300 millisecond budget. About a third of the saturating traffic is lost.

**Transition:** "The latency distributions show the difference better."

---

## Page 8 – GBR vs. Non-GBR (Iván, 1:25)

**Key message:** an own BWP protects voice completely; sharing it hurts voice only a little, and the
cause is interference, not missing resources.

> On the left, the voice delay at the top and the web delay at the bottom. The bar goes from the median
> to the 95th percentile, the line from the minimum to the maximum, and the dashed line is the delay budget.
>
> In B the web BWP is full, but the voice result is identical to A, packet for packet: constant delay
> and no jitter. A call needs exactly this: a stable delay. That is why voice gets its own BWP.
>
> In C and D voice shares its BWP. The delay grows by up to 3.5 milliseconds, jitter appears, and up to
> 0.63 percent of the packets are lost, still within what a voice call tolerates. The web suffers much
> more: median delays of 280 to 380 milliseconds, and TCP stalls.
>
> The QoS scheduler does not help, because the problem is interference: with both gNBs transmitting all
> the time on BWP0, the voice SINR falls from 36–51 dB to about 14 dB, and up to half of the voice blocks
> need a retransmission. No scheduler in our cell can remove the neighbour's interference.

**Transition:** "Let's look at the web traffic packet by packet."

---

## Page 9 – PCAP: handshake and download (Iván, 0:45)

**Key message:** the capture confirms the web traffic model and gives the real round-trip time.

> We captured the traffic on the link of each remote host. Here is the web session of UE5, seen from its
> server RH1 in Wireshark. The TCP handshake takes 11.6 milliseconds. Then the browser requests the page
> with 350 bytes, and the server answers with the main object, 2634 bytes. After the client parses it, the
> embedded objects follow, one per round trip.
>
> The minimum round-trip time is 11.5 milliseconds: twice the 5 millisecond link to the server, plus one
> uplink and one downlink transmission on the radio. On average it is about 20 milliseconds.

**Transition:** "The same capture also shows how losses look."

---

## Page 10 – PCAP: TCP losses (Iván, 0:50)

**Key message:** a normal loss is repaired in milliseconds; under saturation TCP stalls for seconds.

> In the normal run there is one loss event: five downlink segments lost on the radio. UE5 sends three
> duplicate ACKs and the server retransmits them; TCP repairs the loss in a few milliseconds. This agrees
> with the PDCP counters, 277 packets sent and 272 received, and with FlowMonitor.
>
> In the saturated run C it is very different. The mean round-trip time jumps from 20 milliseconds to
> 813, the retransmission time-out doubles after every failure, from 3 to 5 to almost 10 seconds, and the
> web session stops for seconds at a time. This is why the web delays in the saturation test were so high.

**Transition:** "Javier continues with the radio environment and the mobile user."

---

## Pages 11–12 – Radio environment maps (Javier, 0:45)

**Key message:** coverage is complete, but the area between the gNBs suffers interference.

> These are the radio environment maps of BWP0. On the left, the SNR with the best beam and no
> interference: it is positive everywhere, so the whole area is covered. In the middle, the worst-case SINR,
> when the other gNB transmits all the time: 15 percent of the area is below 0 dB, mainly between the two
> gNBs and along their axis, where both see the position in line of sight. On the right, the interference.
>
> The path of UE6 is the arrow. It crosses exactly this weak zone, so we expect problems there.

**Transition:** "And that is what we see for UE6."

---

## Page 13 – Mobile UE6 (Javier, 1:10)

**Key message:** the handover works and is fast; the losses come from the cell edge.

> The graph follows UE6 along its path. At the top, the signal level of both cells: the serving cell gets
> weaker and the neighbour stronger. The handover starts at 6.656 seconds, slightly before the midpoint,
> because fading made cell 2 look 3 dB stronger for the whole time-to-trigger. The random access to the new
> cell takes about 1 millisecond, and there is no ping-pong afterwards.
>
> In the middle, the SINR. In the zone between about 70 and 125 metres from gNB0 it collapses to between
> −10 and +5 dB, and at the bottom you see many corrupted blocks there. So the 2.3 percent loss of UE6
> comes from the cell edge, not from the handover itself.
>
> One more finding: with other random seeds the handover moved between 6.7 and 10.3 seconds, without any
> load. A single run is not enough to compare handover times.

**Transition:** "Now the delay of every UE over time."

---

## Page 14 – Delay over time (Javier, 0:40)

**Key message:** voice is flat and dominated by uplink access; UE6 only suffers at the edge.

> Voice is a flat line at 16 to 17 milliseconds. About 94 percent of it is uplink access: the UE has to
> ask for a grant, gets a small one, sends the packet in three pieces, reports its buffer and waits again.
>
> UE6 has 5.5 milliseconds near a gNB, which is the 5 millisecond server link plus half a millisecond on the
> radio. At the cell edge, before and after the handover, it rises to 35–80 milliseconds. The handover itself
> causes no peak.

**Transition:** "We also answered three more questions of the assignment."

---

## Page 15 – Also analysed (Javier, 0:25)

**Key message:** the remaining questions are answered; the details are in the report.

> We compared the throughput per layer: for 68.8 kilobits per second of voice, the radio carries 108
> because of headers and padding. We identified the control messages between UEs and gNBs and their
> purpose. And the random access took 1.018 milliseconds for every UE, without collisions. All the details
> are in the report.

**Transition:** "To finish, the issues and our recommendations."

---

## Pages 16–17 – Issues and recommendations (Javier, 0:55)

**Key message:** we solved the problems we found, and each recommendation follows from a result.

> We had three main issues. First, the downlink ignored our service-to-BWP mapping, because 5G-LENA
> automatically moves each UE to its strongest BWP. We disabled that switch and ran everything again.
> Second, the QoS scheduler crashed at 14.36 seconds with an internal assertion, a bug of the module; we ran
> all scenarios for 14 seconds, which gives the same results up to that time. Third, smaller problems with the
> REM plots and the NetAnim positions.
>
> Our recommendations: give guaranteed traffic its own BWP; coordinate the interference between cells; for
> voice, use pre-configured uplink grants and header compression; use smaller buffers and a separate flow for
> the web; trigger the handover earlier; and always average several seeds and longer runs.

**Transition:** "Iván will summarise."

---

## Page 18 – Conclusions (Iván, 0:35)

**Key message:** the four take-aways.

> To conclude: a separate BWP is the strongest protection for guaranteed traffic. The non-guaranteed flows
> absorb the congestion as hundreds of milliseconds of delay and TCP time-outs. The losses of the mobile UE
> come from the cell edge, not from the handover. And our limits: one seed per scenario, short runs, and
> ideal control signalling between the gNBs.
>
> Thank you for your attention. We are happy to answer your questions.

---

## Possible questions and short answers

| Question | Answer |
|---|---|
| Why is this NSA if there is no LTE? | The core is the 4G EPC, as in NSA. 5G-LENA has no LTE anchor, so the radio is NR only. |
| Why is voice on the lowest numerology? | Voice does not need short slots: its delay (16–17 ms) is mostly uplink access, far below its 100 ms budget. What protects it is having its own BWP. |
| Why did the QoS scheduler not help? | The damage came from inter-cell interference (SINR 36–51 → 13.7 dB). A scheduler in one cell cannot remove the neighbour's interference, and PF already favours low-rate UEs. |
| Why 14 s and not longer? | The QoS scheduler of 5G-LENA crashes at 14.36 s in D. The simulation is deterministic, so 14 s runs equal the first 14 s of longer runs. |
| Why did the handover happen before the midpoint? | Fast fading made cell 2 appear 3 dB stronger for 256 ms slightly early. With other seeds it moved between 6.7 and 10.3 s. |
| Why is UE6's SINR so low at the edge? | It is an open question: gNB1 sends no data on BWP2 before the handover, so it is not data interference. Possible causes are fast fading, the 100 ms beam update or other neighbour signals; our runs do not separate them. |
| Why is the web loss so high in some flows? | The web flows carry few packets (mean reading time 30 s), so one lost packet is several percent. In A, 1.3 % is five packets. |
| Why does voice need 108 kbit/s on the radio? | 28 B of UDP/IP, 2 B of PDCP and 2 B of RLC headers per 172 B packet, plus MAC padding to the transport block size. |
| Is the handover interruption realistic? | No: RRC and X2 are ideal in the simulation, so the real interruption would be longer than about 1 ms. |
