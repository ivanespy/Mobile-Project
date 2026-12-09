/*
 * MPA-KPM 26/27Z - Semestral project, Assignment 4: 5G NR simulation in ns-3 (5G-LENA "nr" module)
 *
 *   RemoteHost0 (10.1.0.2) --p2p--+
 *                                 +-- PGW -- SGW --+-- gNB0 (cell 1) ))) UE0 UE2 UE4
 *   RemoteHost1 (10.2.0.2) --p2p--+                |          ||X2           + mobile UE6 --->
 *                                                  +-- gNB1 (cell 2) ))) UE1 UE3 UE5
 *
 *  - 2 gNBs and 6 stationary UEs created with GridScenarioHelper. The UEs are placed around
 *    their gNB on a circle with 120 deg separation (even UEs -> gNB0, odd UEs -> gNB1).
 *  - A 7th UE moves from gNB0 towards gNB1 (ConstantVelocity) and is handed over (A3 RSRP).
 *  - mmWave carrier (28 GHz), UMa propagation, 3 BWPs with numerologies 2, 3 and 4.
 *  - Traffic:
 *      UE0 (gNB0) <-> UE1 (gNB1)   phone call, UDP CBR in both directions, GBR flow (5QI 1)
 *      UE2, UE3 -> RemoteHost0     web browsing (3GPP HTTP over TCP), Non-GBR flow (5QI 8)
 *      UE4, UE5 -> RemoteHost1     web browsing (3GPP HTTP over TCP), Non-GBR flow (5QI 8)
 *      RemoteHost0 -> mobile UE6   UDP CBR downlink stream, Non-GBR flow (5QI 80)
 *      --satRate                   extra Non-GBR UDP load on the web flows to saturate a BWP
 *
 * Results are written to scratch/mobile_project/results: NR traces, PCAP of the remote host
 * links, flowmon.xml, the NetAnim animation mobile-anim.xml, the RSRP/RSRQ of the mobile UE
 * (Ue6Measurements.txt), the delay of each UE over time (DelayOverTime.txt) and the radio
 * environment maps (--rem=1).
 *
 * Examples:
 *  ./ns3 run "scratch/mobile_project/main"
 *  ./ns3 run "scratch/mobile_project/main --simTime=20 --gnbTxPower=40"
 *  ./ns3 run "scratch/mobile_project/main --bwpWeb=0 --satRate=150Mbps --scheduler=Qos"
 *  ./ns3 run "scratch/mobile_project/main --rem=1 --remBwpId=0"
 *
 * Code organisation (12 blocks):
 *   0  Includes and global variables          7  Scenario printout
 *   1  Trace sinks (RRC events)               8  Traffic and QoS flows
 *   2  Parameters and command line            9  Measurement probes
 *   3  Fixed values and global defaults      10  Radio environment map or NR traces
 *   4  Topology and mobility                 11  Run
 *   5  NR configuration                      12  Results and cleanup
 *   6  Internet side, IP addressing, attachment and X2
 *  10b NetAnim animation (map of the nodes and links, opened with NetAnim)
 */

// ==============================================================================================
// BLOCK 0 - Includes and global variables
// Loads the ns-3 modules (nr-module is 5G-LENA) and declares the few variables shared between
// main() and the trace sinks of block 1.
// ==============================================================================================
#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/netanim-module.h" // NetAnim animation (block 10b)
#include "ns3/network-module.h"
#include "ns3/nr-module.h" // 5G LENA
#include "ns3/point-to-point-module.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <memory>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("MobileProject5G");

namespace
{

std::map<uint64_t, std::string> g_ueNames; //!< IMSI -> "UEx-role", used in the prints
std::map<uint64_t, Time> g_raStart;        //!< IMSI -> time the random access started
Ptr<MobilityModel> g_mobileUeMobility;     //!< mobility model of the moving UE
uint32_t g_handoverCount = 0;
std::ofstream g_ue6MeasFile;                //!< RSRP/RSRQ of the moving UE (Ue6Measurements.txt)
std::vector<Vector> g_gnbPositions;         //!< gNB positions, to compute the UE6 - gNB distances

// Delay over time (task 2.6): the delay of every received packet/object is added to a 100 ms window
struct DelayBin
{
    uint32_t n = 0;     //!< packets (or web objects) received in the window
    double sumMs = 0.0; //!< sum of their delays [ms]
    double maxMs = 0.0; //!< largest delay in the window [ms]
};
const double g_delayWindow = 0.1; //!< window length [s]
std::map<std::tuple<std::string, std::string, int64_t>, DelayBin> g_delayBins; //!< (UE, traffic, window) -> delays
std::map<Ipv4Address, std::string> g_ipNames; //!< UE IP -> "UEx-role", to name the web requests at the server
// ----- end of block 0 -----

// ==============================================================================================
// BLOCK 1 - Trace sinks (RRC events)
// Functions written now but called later by ns-3, during the run, every time the RRC of a UE
// reports an event: random access, RRC connection and handover (cell reselection).
// They are connected to every UE in block 9.
// ==============================================================================================

// Prints the current simulation time and the name of the UE in front of every event
std::ostream&
Log(uint64_t imsi)
{
    return std::cout << std::fixed << std::setprecision(3) << Simulator::Now().GetSeconds()
                     << " s  " << g_ueNames[imsi] << ": ";
}

// RRC trace sinks: random access, connection and handover (cell reselection)
void
UeStateTransition(uint64_t imsi, uint16_t, uint16_t, NrUeRrc::State, NrUeRrc::State newState)
{
    // The RA starts with the initial access or with the handover to the target cell
    if (newState == NrUeRrc::IDLE_RANDOM_ACCESS || newState == NrUeRrc::CONNECTED_HANDOVER)
    {
        g_raStart[imsi] = Simulator::Now();
    }
}

void
UeRandomAccessSuccessful(uint64_t imsi, uint16_t cellId, uint16_t rnti)
{
    double raMs = (Simulator::Now() - g_raStart[imsi]).GetSeconds() * 1e3;
    Log(imsi) << "random access to cell " << cellId << " OK (RNTI " << rnti << "), took " << raMs
              << " ms" << std::endl;
}

void
UeConnectionEstablished(uint64_t imsi, uint16_t cellId, uint16_t)
{
    Log(imsi) << "RRC connection established with cell " << cellId << std::endl;
}

void
UeHandoverStart(uint64_t imsi, uint16_t cellId, uint16_t, uint16_t targetCellId)
{
    Log(imsi) << "HANDOVER START cell " << cellId << " -> cell " << targetCellId << " (UE at x = "
              << g_mobileUeMobility->GetPosition().x << " m)" << std::endl;
}

void
UeHandoverEndOk(uint64_t imsi, uint16_t cellId, uint16_t)
{
    ++g_handoverCount;
    Log(imsi) << "HANDOVER OK, now served by cell " << cellId << std::endl;
}

// PHY measurement sink of the moving UE (task 2.6: signal level vs distance and cell reselection).
// Every 200 ms the PHY of BWP0 reports the RSRP/RSRQ of the serving cell and of the neighbour;
// these are the values the RRC filters and gives to the A3 handover algorithm.
void
Ue6Measurement(uint16_t rnti, uint16_t cellId, double rsrp, double rsrq, bool isServing, uint8_t)
{
    Vector pos = g_mobileUeMobility->GetPosition();
    g_ue6MeasFile << Simulator::Now().GetSeconds() << "\t" << pos.x;
    for (const auto& gnb : g_gnbPositions) // horizontal distance to gNB0 and to gNB1
    {
        g_ue6MeasFile << "\t" << std::hypot(pos.x - gnb.x, pos.y - gnb.y);
    }
    g_ue6MeasFile << "\t" << cellId << "\t" << isServing << "\t" << rnti << "\t" << rsrp << "\t"
                  << rsrq << "\n";
}

// Delay sinks (task 2.6: average delay of each UE over time). Each delay goes into its 100 ms window
void
RecordDelay(const std::string& ue, const std::string& traffic, Time delay)
{
    auto window = static_cast<int64_t>(std::floor(Simulator::Now().GetSeconds() / g_delayWindow));
    DelayBin& bin = g_delayBins[{ue, traffic, window}];
    double ms = delay.GetSeconds() * 1e3;
    bin.n++;
    bin.sumMs += ms;
    bin.maxMs = std::max(bin.maxMs, ms);
}

// UDP packet received (voice, UE6 stream, saturating load): UdpClient writes the send time in a
// SeqTs header, so delay = now - send time (one-way, application to application)
void
UdpRxDelay(std::string ue, std::string traffic, Ptr<const Packet> p, const Address&, const Address&)
{
    SeqTsHeader seqTs;
    p->PeekHeader(seqTs);
    RecordDelay(ue, traffic, Simulator::Now() - seqTs.GetTs());
}

// Web page object fully received by the UE: time from the server sending it to the last byte
void
HttpClientRxDelay(std::string ue, const Time& delay, const Address&)
{
    RecordDelay(ue, "web DL (object)", delay);
}

// Web request received by the server: time from the UE sending it (uplink)
void
HttpServerRxDelay(const Time& delay, const Address& from)
{
    Ipv4Address ip = InetSocketAddress::ConvertFrom(from).GetIpv4();
    RecordDelay(g_ipNames[ip], "web UL (request)", delay);
}

// Prints the simulated time every second, so that a long run shows its progress
void
PrintProgress(double simTime)
{
    std::cout << "  ... simulated " << std::fixed << std::setprecision(0)
              << Simulator::Now().GetSeconds() << " / " << simTime << " s" << std::endl;
    Simulator::Schedule(Seconds(1.0), &PrintProgress, simTime);
}

} // namespace
// ----- end of block 1 -----

int
main(int argc, char* argv[])
{
    // ==========================================================================================
    // BLOCK 2 - Parameters and command line
    // Default values of the simulation parameters. Each one can be changed when the program is
    // launched with --name=value (task 2.1), and wrong values stop the program right away.
    // ==========================================================================================
    double simTime = 15.0;          // [s]
    double gnbTxPower = 35.0;       // total gNB Tx power, split equally among the BWPs [dBm]
    double centralFrequency = 28e9; // mmWave carrier (FR2) [Hz]
    uint16_t numerologyBwp0 = 2;    // 60 kHz SCS
    uint16_t numerologyBwp1 = 3;    // 120 kHz SCS
    uint16_t numerologyBwp2 = 4;    // 240 kHz SCS
    double ueSpeed = 10.0;          // speed of the mobile UE [m/s]
    std::string scheduler = "PF";   // PF, RR, MR or Qos
    uint32_t bwpVoice = 0;          // BWP of the voice call (GBR)
    uint32_t bwpWeb = 1;            // BWP of the web browsing (Non-GBR)
    std::string satRate = "0Mbps";  // extra Non-GBR UDP DL load per web UE (0 = off)
    bool rem = false;               // generate a radio environment map instead of the run
    uint16_t remBwpId = 0;          // BWP of the REM
    bool netanim = true;            // write the NetAnim animation file (mobile-anim.xml)

    CommandLine cmd(__FILE__);
    cmd.AddValue("simTime", "Simulation time [s]", simTime);
    cmd.AddValue("gnbTxPower", "Total gNB Tx power [dBm]", gnbTxPower); // total power, split equally among the BWPs
    cmd.AddValue("centralFrequency", "Central carrier frequency [Hz]", centralFrequency); // mmWave FR2
    cmd.AddValue("numerologyBwp0", "Numerology of BWP 0", numerologyBwp0); // what is BWP? Bandwidth Part, a part of the carrier bandwidth with a specific numerology (SCS)
    cmd.AddValue("numerologyBwp1", "Numerology of BWP 1", numerologyBwp1);
    cmd.AddValue("numerologyBwp2", "Numerology of BWP 2", numerologyBwp2);
    cmd.AddValue("ueSpeed", "Speed of the mobile UE [m/s]", ueSpeed);
    cmd.AddValue("scheduler", "MAC scheduler: PF, RR, MR or Qos", scheduler);
    cmd.AddValue("bwpVoice", "BWP of the voice call (GBR)", bwpVoice);
    cmd.AddValue("bwpWeb", "BWP of the web browsing (Non-GBR)", bwpWeb);
    cmd.AddValue("satRate", "Extra Non-GBR UDP DL rate per web UE to saturate a BWP", satRate);
    cmd.AddValue("rem", "Generate a radio environment map (the simulation stops after it)", rem);
    cmd.AddValue("remBwpId", "BWP for which the REM is generated", remBwpId);
    cmd.AddValue("netanim", "Write the NetAnim animation file mobile-anim.xml", netanim); // --netanim=0 to skip it
    cmd.Parse(argc, argv); //end of command line parsing

    NS_ABORT_MSG_IF(centralFrequency < 24.25e9, "The carrier must be in the mmWave band"); //Program aborts if the central frequency is below 24.25 GHz, which is the lower limit of the mmWave band (FR2) according to 3GPP specifications.
    NS_ABORT_MSG_IF(bwpVoice > 2 || bwpWeb > 2 || remBwpId > 2, "Only BWP 0, 1 and 2 exist"); //Only three bandwidth parts (BWPs) are available in this simulation, so the BWP indices for voice, web, and REM must be 0, 1, or 2.
    // ----- end of block 2 -----

    // ==========================================================================================
    // BLOCK 3 - Fixed values and global defaults
    // Values of the scenario that do not change from run to run, the folder where all the
    // results are written and two defaults applied to every RLC entity and channel created later.
    // ==========================================================================================

    // Fixed scenario values
    const uint16_t gnbNum = 2;
    const uint16_t ueNum = 6;          // stationary UEs (the mobile UE is added on top)
    const double gnbDistance = 200.0;  // [m]
    const double ueRadius = 50.0;      // distance of the stationary UEs from their gNB [m]
    // Position of gNB0, every other node is placed relative to it. Moved away from (0,0) so that
    // all the nodes have positive coordinates: NetAnim only draws its grid from (0,0) upwards.
    // Moving the whole scenario does not change the results, only the distances matter.
    const Vector origin(50.0, 150.0, 0.0); // gNB0 at (50,150), gNB1 at (250,150)
    const uint32_t numBwps = 3;         // number of BWPs in the carrier(3 BWPs of 100 MHz each, one numerology each)
    const uint32_t bwpMobile = 2;      // BWP of the mobile UE stream
    const uint16_t numerologies[numBwps] = {numerologyBwp0, numerologyBwp1, numerologyBwp2};
    const double appStart = 1.0;       // [s]

    // All the output files (NR traces, PCAP, REM, flowmon.xml) go to the results directory
    std::string outputDir = "scratch/mobile_project/results"; //folder for the output files
    std::filesystem::create_directories(outputDir);
    std::filesystem::current_path(outputDir);

    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(10 * 1024 * 1024)); // 10 MB is the maximum transmit buffer size, to avoid packet drops in the RLC layer
    // The channel of the mobile UE has to follow its movement
    Config::SetDefault("ns3::ThreeGppChannelModel::UpdatePeriod", TimeValue(MilliSeconds(100))); // The channel model updates every 100 ms to track the movement of the mobile UE
    // 5G-LENA (nr v5.1) lets a UE move its primary BWP to the BWP it receives strongest, and the
    // gNB then sends ALL the downlink of that UE on it, ignoring the QoS flow -> BWP mapping of
    // block 5 (voice ended up on BWP1, web and UE6 on BWP2). A huge hysteresis turns this switch
    // off, so every flow stays on the BWP chosen for its 5QI in both directions
    Config::SetDefault("ns3::NrUeRrc::BwpSwitchHysteresis", DoubleValue(1000.0)); // [dB], never reached
    // ----- end of block 3 -----

    // ==========================================================================================
    // BLOCK 4 - Topology and mobility (tasks 2.1 / 2.2)
    // Creates the 2 gNBs and the 6 stationary UEs with GridScenarioHelper (constant position)
    // and places each UE on a circle around its gNB. Then adds a 7th UE with a constant
    // velocity that drives from gNB0 towards gNB1, which triggers the handover.
    // ==========================================================================================
    GridScenarioHelper gridScenario;
    gridScenario.SetRows(1);
    gridScenario.SetColumns(gnbNum);
    gridScenario.SetHorizontalBsDistance(gnbDistance);
    gridScenario.SetVerticalBsDistance(gnbDistance);
    gridScenario.SetStartingPosition(origin); // first gNB here, the next one gnbDistance to the right
    gridScenario.SetBsHeight(25.0); // UMa base station height
    gridScenario.SetUtHeight(1.5);
    gridScenario.SetSectorization(GridScenarioHelper::SINGLE);
    gridScenario.SetBsNumber(gnbNum);
    gridScenario.SetUtNumber(ueNum);
    gridScenario.SetScenarioHeight(gnbDistance);
    gridScenario.SetScenarioLength(gnbDistance * gnbNum);
    gridScenario.CreateScenario(); // ConstantPositionMobilityModel -> stationary UEs

    NodeContainer gnbNodes = gridScenario.GetBaseStations();
    NodeContainer staticUeNodes = gridScenario.GetUserTerminals();

    // Place the UEs around their gNB: UE i -> gNB (i % 2), angle (i % 3) * 120 deg
    for (uint32_t i = 0; i < staticUeNodes.GetN(); ++i)
    {
        Vector gnbPos = gnbNodes.Get(i % gnbNum)->GetObject<MobilityModel>()->GetPosition();
        double angle = (i % 3) * 120.0 * M_PI / 180.0;
        staticUeNodes.Get(i)->GetObject<MobilityModel>()->SetPosition(
            Vector(gnbPos.x + ueRadius * std::cos(angle), gnbPos.y + ueRadius * std::sin(angle), 1.5));
    }

    // Mobile UE: constant velocity along the gNB0 -> gNB1 axis, which triggers the handover
    NodeContainer mobileUeNode;
    mobileUeNode.Create(1);
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantVelocityMobilityModel");
    mobility.Install(mobileUeNode);
    Ptr<ConstantVelocityMobilityModel> cvmm =
        mobileUeNode.Get(0)->GetObject<ConstantVelocityMobilityModel>();
    cvmm->SetPosition(Vector(origin.x + 30.0, origin.y + 20.0, 1.5)); // (80,170): gNB0 + 30 m in x and + 20 m in y
    cvmm->SetVelocity(Vector(ueSpeed, 0.0, 0.0));
    g_mobileUeMobility = cvmm;

    NodeContainer ueNodes; // UE0..UE5 stationary, UE6 mobile
    ueNodes.Add(staticUeNodes);
    ueNodes.Add(mobileUeNode);
    const uint32_t mobileUe = ueNodes.GetN() - 1;
    // ----- end of block 4 -----

    // ==========================================================================================
    // BLOCK 5 - NR configuration (task 2.3)
    // Creates the helpers (EPC core, NR radio, beamforming) and configures the radio part:
    // 28 GHz band split into 3 BWPs, UMa channel, antennas and beams, MAC scheduler, A3
    // handover and which QoS flow goes to which BWP. Then installs the NR devices on the nodes
    // and sets the numerology and Tx power of every BWP.
    // ==========================================================================================
    // The three helpers: they do not simulate anything themselves, they build and connect the objects for us
    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>(); // core network: creates PGW, SGW, MME and the GTP-U tunnels (S1-U, S5)
    Ptr<IdealBeamformingHelper> beamformingHelper = CreateObject<IdealBeamformingHelper>(); // decides where each gNB and UE points its beam
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>(); // radio side: builds the gNB and UE devices with PHY, MAC, RLC, PDCP and RRC
    nrHelper->SetBeamformingHelper(beamformingHelper); // the NR helper will use this beamforming helper
    nrHelper->SetEpcHelper(epcHelper); // and this core, so every gNB is connected to the SGW (S1) when it is installed

    // One mmWave band with one CC divided into 3 BWPs of 100 MHz (one numerology each)
    CcBwpCreator ccBwpCreator; // tool that splits the spectrum into band -> component carriers (CC) -> BWPs
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency, numBwps * 100e6, 1); // band at 28 GHz, 3 x 100 MHz = 300 MHz wide, 1 CC
    bandConf.m_numBwp = numBwps; // that CC is cut into 3 BWPs of 100 MHz each
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf); // builds the band: BWP0 27.9, BWP1 28.0, BWP2 28.1 GHz (centres)

    // 3GPP UMa propagation (LOS, no shadowing)
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>(); // builds the radio channel (path loss + fading) of the band
    channelHelper->ConfigureFactories("UMa", "LOS", "ThreeGpp"); // Urban Macro scenario of 3GPP TR 38.901, always line of sight
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false)); // no random shadowing, so the signal depends only on the distance
    channelHelper->AssignChannelsToBands({band}); // gives this channel to every BWP of the band
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band}); // list of the 3 BWPs, needed to install the devices

    // Ideal beamforming, refreshed every 100 ms to follow the mobile UE
    beamformingHelper->SetAttribute("BeamformingMethod",
                                    TypeIdValue(DirectPathBeamforming::GetTypeId())); // each beam points straight to the other side (ideal, no beam search)
    beamformingHelper->SetAttribute("BeamformingPeriodicity", TimeValue(MilliSeconds(100))); // beams are recomputed every 100 ms, so they follow the moving UE

    // Antennas
    nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(2)); // UE antenna array: 2 rows
    nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(4)); // x 4 columns = 8 elements
    nrHelper->SetUeAntennaAttribute("AntennaElement",
                                    PointerValue(CreateObject<IsotropicAntennaModel>())); // each element radiates equally in all directions, the gain comes from the array
    nrHelper->SetGnbAntennaAttribute("NumRows", UintegerValue(4)); // gNB antenna array: 4 rows
    nrHelper->SetGnbAntennaAttribute("NumColumns", UintegerValue(8)); // x 8 columns = 32 elements, narrow beam to beat the mmWave path loss
    nrHelper->SetGnbAntennaAttribute("AntennaElement",
                                     PointerValue(CreateObject<IsotropicAntennaModel>())); // isotropic elements also on the gNB
    nrHelper->SetUePhyAttribute("TxPower", DoubleValue(23.0)); // UE uplink power 23 dBm (200 mW, typical phone)

    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerOfdma" + scheduler)); // gNB MAC scheduler chosen with --scheduler: PF, RR, MR or Qos

    // Handover: A3 event based on RSRP
    nrHelper->SetHandoverAlgorithmType("ns3::NrA3RsrpHandoverAlgorithm"); // handover when a neighbour cell is received stronger than the serving one
    nrHelper->SetHandoverAlgorithmAttribute("Hysteresis", DoubleValue(3.0)); // the neighbour must be at least 3 dB stronger (avoids ping-pong)
    nrHelper->SetHandoverAlgorithmAttribute("TimeToTrigger", TimeValue(MilliSeconds(256))); // and stay stronger for 256 ms before the handover starts

    // QoS flow -> BWP mapping (gNB and UE side)
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("GBR_CONV_VOICE", UintegerValue(bwpVoice)); // gNB: voice flows (5QI 1, GBR) are sent on bwpVoice (BWP0)
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_VIDEO_TCP_PREMIUM", UintegerValue(bwpWeb)); // gNB: web flows (5QI 8, Non-GBR) on bwpWeb (BWP1)
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpMobile)); // gNB: mobile UE stream (5QI 80, Non-GBR) on BWP2
    nrHelper->SetUeBwpManagerAlgorithmAttribute("GBR_CONV_VOICE", UintegerValue(bwpVoice)); // same mapping on the UE side, for the uplink
    nrHelper->SetUeBwpManagerAlgorithmAttribute("NGBR_VIDEO_TCP_PREMIUM", UintegerValue(bwpWeb)); // UE: web uplink (HTTP requests, TCP ACKs) on BWP1
    nrHelper->SetUeBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpMobile)); // UE: mobile UE uplink on BWP2

    // Everything configured above is applied now, when the devices are created
    NetDeviceContainer gnbDevs = nrHelper->InstallGnbDevice(gnbNodes, allBwps); // puts a gNB (full NR stack, one PHY per BWP) on the 2 gNB nodes
    NetDeviceContainer ueDevs = nrHelper->InstallUeDevice(ueNodes, allBwps); // puts a UE (full NR stack, one PHY per BWP) on the 7 UE nodes
    nrHelper->AssignStreams({.scenario = &gridScenario, .gnbDevs = gnbDevs, .ueDevs = ueDevs}); // fixes the random numbers, so every run gives the same results

    // Numerology and Tx power of every BWP (total power split equally among the 3 BWPs)
    const double txPowerPerBwp = gnbTxPower - 10.0 * std::log10(numBwps); // 35 dBm - 10*log10(3) = 30.2 dBm per BWP (power divided by 3)
    for (uint32_t g = 0; g < gnbDevs.GetN(); ++g) // for each gNB
    {
        for (uint32_t b = 0; b < numBwps; ++b) // for each of its 3 BWPs
        {
            NrHelper::GetGnbPhy(gnbDevs.Get(g), b)
                ->SetAttribute("Numerology", UintegerValue(numerologies[b])); // BWP b gets numerology 2, 3 or 4 (SCS 60, 120 or 240 kHz)
            NrHelper::GetGnbPhy(gnbDevs.Get(g), b)->SetAttribute("TxPower", DoubleValue(txPowerPerBwp)); // and its share of the gNB power
        }
    }
    // ----- end of block 5 -----

    // ==========================================================================================
    // BLOCK 6 - Internet side, IP addressing, attachment and X2 (task 2.1)
    // Creates the 2 remote hosts and links them to the PGW (SGi), gives IP addresses and routes
    // to the hosts and the UEs, attaches every UE to its gNB, connects the two gNBs with X2
    // and gives each UE a readable name for the printouts.
    // ==========================================================================================
    // The PGW (and the SGW) were already created inside epcHelper in block 5, here we only take
    // a pointer to the PGW node, because it is the gateway between the mobile network and the Internet
    Ptr<Node> pgw = epcHelper->GetPgwNode();
    NodeContainer remoteHosts; // the 2 servers on the Internet side
    remoteHosts.Create(2);     // empty nodes, they still have no stack and no links
    InternetStackHelper internet;
    internet.Install(remoteHosts); // adds IPv4, TCP, UDP and routing to the hosts

    // Wired link PGW <-> remote host (the SGi interface). It is made very fast so that the
    // bottleneck is always the radio part and not the Internet side
    PointToPointHelper p2p;
    p2p.SetDeviceAttribute("DataRate", DataRateValue(DataRate("10Gbps"))); // link capacity
    p2p.SetDeviceAttribute("Mtu", UintegerValue(2500)); // bigger than 1500 B, so packets are not fragmented
    p2p.SetChannelAttribute("Delay", TimeValue(MilliSeconds(5))); // one-way delay, like a path through the Internet

    Ipv4StaticRoutingHelper ipv4RoutingHelper; // used to write routes by hand
    std::vector<Ipv4Address> remoteHostAddr;   // IP of each remote host, used later by the apps
    // There are 2 remote hosts: create a network between each remote host and its own interface
    // of the PGW over a P2P link, saving the host's address to use later as the app server/sink address
    for (uint32_t i = 0; i < remoteHosts.GetN(); ++i)
    {
        // Remote host i: network 10.<i+1>.0.0/24 (PGW .1, host .2)
        NetDeviceContainer link = p2p.Install(pgw, remoteHosts.Get(i)); // device 0 on the PGW(.1), device 1 on the host(.2), just define the assignment
        Ipv4AddressHelper ipv4h;
        std::string base = "10." + std::to_string(i + 1) + ".0.0"; //the network address
        ipv4h.SetBase(base.c_str(), "255.255.255.0"); //mask address(/24)
        Ipv4InterfaceContainer ifaces = ipv4h.Assign(link); // first device gets .1 (PGW), second gets .2 (host), do the IP assignment
        remoteHostAddr.push_back(ifaces.GetAddress(1)); // keep the host address (10.<i+1>.0.2)

        // Default route of the host towards the PGW (UE network 7.0.0.0/8)
        // Every packet the host sends (e.g. to a UE 7.0.0.x) goes to the PGW (.1) through
        // interface 1 (interface 0 is the loopback). The PGW then tunnels it to the right gNB
        ipv4RoutingHelper.GetStaticRouting(remoteHosts.Get(i)->GetObject<Ipv4>())
            ->SetDefaultRoute(ifaces.GetAddress(0), 1);

        // Capture all the packets on the host side of the link (promiscuous), they are saved
        // as pcap-remote-host-<i>-<node>-<device>.pcap and can be opened in Wireshark
        p2p.EnablePcap("pcap-remote-host-" + std::to_string(i), link.Get(1), true);
    }

    // UEs get addresses from 7.0.0.0/8
    internet.Install(ueNodes); // IP stack on the 7 UEs
    // The EPC gives every UE an IP from the PGW address pool (7.0.0.2, 7.0.0.3, ...) and also
    // sets the default route of each UE towards the PGW, so we do not have to write it by hand
    Ipv4InterfaceContainer ueIfaces = epcHelper->AssignUeIpv4Address(ueDevs);

    // Stationary UE i -> gNB (i % 2), mobile UE -> gNB0. X2 between the gNBs for the handover.
    // Attaching starts at t = 0: random access, RRC connection and the default bearer of each UE
    for (uint32_t i = 0; i < staticUeNodes.GetN(); ++i)
    {
        nrHelper->AttachToGnb(ueDevs.Get(i), gnbDevs.Get(i % gnbNum)); // even UEs -> gNB0, odd UEs -> gNB1
    }
    nrHelper->AttachToGnb(ueDevs.Get(mobileUe), gnbDevs.Get(0)); // the mobile UE starts near gNB0
    nrHelper->AddX2Interface(gnbNodes); // link gNB0 <-> gNB1, used to prepare the handover and forward data

    // UE roles: UE0, UE1 voice | UE2, UE3 web on RemoteHost0 | UE4, UE5 web on RemoteHost1
    // Save a readable name for each IMSI, so the trace sinks of block 1 can print "UE6-mobile"
    // instead of a number
    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        std::string role = (i < 2) ? "voice" : (i == mobileUe ? "mobile" : "web"); // role from the UE index
        g_ueNames[DynamicCast<NrUeNetDevice>(ueDevs.Get(i))->GetImsi()] =
            "UE" + std::to_string(i) + "-" + role; // e.g. "UE2-web"
    }
    // ----- end of block 6 -----

    // ==========================================================================================
    // BLOCK 7 - Scenario printout
    // Prints every element of the network (gNBs, remote hosts, UEs with IP, IMSI, serving gNB
    // and position) and the radio settings, so that each run documents its own scenario.
    // ==========================================================================================
    std::cout << "================ Scenario ================" << std::endl;
    for (uint32_t i = 0; i < gnbNodes.GetN(); ++i)
    {
        std::cout << "gNB" << i << " (cell " << DynamicCast<NrGnbNetDevice>(gnbDevs.Get(i))->GetCellId()
                  << ")  position " << gnbNodes.Get(i)->GetObject<MobilityModel>()->GetPosition()
                  << std::endl;
    }
    for (uint32_t i = 0; i < remoteHosts.GetN(); ++i)
    {
        std::cout << "RemoteHost" << i << "  IP " << remoteHostAddr[i] << std::endl;
    }
    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        uint64_t imsi = DynamicCast<NrUeNetDevice>(ueDevs.Get(i))->GetImsi();
        std::cout << std::left << std::setw(10) << g_ueNames[imsi] << std::right << " IP "
                  << ueIfaces.GetAddress(i) << "  IMSI " << imsi << "  gNB"
                  << (i == mobileUe ? 0 : i % gnbNum) << "  position "
                  << ueNodes.Get(i)->GetObject<MobilityModel>()->GetPosition();
        if (i == mobileUe)
        {
            std::cout << "  (moving +x at " << ueSpeed << " m/s)";
        }
        std::cout << std::endl;
    }
    std::cout << "UMa, carrier " << centralFrequency / 1e9 << " GHz, gNB Tx power " << gnbTxPower
              << " dBm (" << txPowerPerBwp << " dBm per BWP), scheduler " << scheduler << std::endl;
    for (uint32_t b = 0; b < numBwps; ++b)
    {
        std::cout << "BWP" << b << ": " << allBwps[b].get()->m_centralFrequency / 1e9 << " GHz, "
                  << allBwps[b].get()->m_channelBandwidth / 1e6 << " MHz, numerology "
                  << numerologies[b] << " (SCS " << 15 * (1 << numerologies[b]) << " kHz)"
                  << std::endl;
    }
    std::cout << "QoS flows: voice (GBR) -> BWP" << bwpVoice << ", web (NGBR) -> BWP" << bwpWeb
              << ", mobile UE (NGBR) -> BWP" << bwpMobile << ", saturating load " << satRate
              << std::endl;
    // ----- end of block 7 -----

    // ==========================================================================================
    // BLOCK 8 - Traffic and QoS flows (task 2.4)
    // Installs the applications (phone call, web browsing, optional saturating load and the
    // mobile UE stream) and, for each one, a dedicated QoS flow (GBR or Non-GBR) with packet
    // filters that pick its packets by port. Finally sets when the applications start and stop.
    // ==========================================================================================
    // Each service uses its own port: the packet filters use it to put the packets in the right
    // QoS flow, and block 12 uses it to recognise the flows in the FlowMonitor results
    const uint16_t voicePort = 5004;  // usual RTP port of a voice call
    const uint16_t httpPort = 80;     // HTTP port of the web servers
    const uint16_t satPort = 4000;    // extra UDP load used to saturate the BWP
    const uint16_t mobilePort = 6000; // UDP stream towards the mobile UE6
    ApplicationContainer serverApps;  // all the receivers, started and stopped together at the end
    ApplicationContainer clientApps;  // all the senders

    // --- Phone call UE0 <-> UE1: UDP CBR in both directions (G.711-like), GBR flow ----------
    // The call is not direct: UE0 -> gNB0 -> SGW/PGW -> gNB1 -> UE1, the PGW sends it back down
    NrGbrQosInformation gbr;         // the rates the network has to reserve for the call
    gbr.gbrDl = gbr.gbrUl = 100000;  // GBR 100 kbit/s per direction (the call needs ~80 kbit/s with UDP/IP headers) [bit/s]
    gbr.mbrDl = gbr.mbrUl = 200000;  // MBR: the flow never gets more than 200 kbit/s
    NrQosFlow voiceFlow(NrQosFlow::GBR_CONV_VOICE, gbr); // 5QI 1: GBR conversational voice, delay budget 100 ms
    for (uint32_t self = 0; self < 2; ++self) // first UE0 (self) talks to UE1 (peer), then the other way round
    {
        uint32_t peer = 1 - self; // the other side of the call (0 -> 1, 1 -> 0)

        UdpServerHelper voiceServer(voicePort);                 // receiver: listens on port 5004, counts packets and losses
        serverApps.Add(voiceServer.Install(ueNodes.Get(self))); // installed on this UE

        UdpClientHelper voiceClient(ueIfaces.GetAddress(peer), voicePort); // sender towards the IP of the other UE, port 5004
        voiceClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF)); // no limit, it sends until it is stopped
        voiceClient.SetAttribute("PacketSize", UintegerValue(172)); // 160 B + 12 B RTP
        voiceClient.SetAttribute("Interval", TimeValue(MilliSeconds(20))); // one packet every 20 ms = 50 packets/s (64 kbit/s codec)
        clientApps.Add(voiceClient.Install(ueNodes.Get(self))); // the sender also runs on this UE

        // DL: packets to the local voice port, UL: packets to the voice port of the peer
        Ptr<NrQosRule> rule = Create<NrQosRule>(); // the rule (like the TFT) that says which packets go into the flow
        NrQosRule::PacketFilter dl;                // "local" = port on the UE side
        dl.localPortStart = dl.localPortEnd = voicePort; // packets arriving at my port 5004 = the voice I receive
        rule->Add(dl);
        NrQosRule::PacketFilter ul;                // "remote" = port on the other side
        ul.remotePortStart = ul.remotePortEnd = voicePort; // packets sent to the port 5004 of the peer = the voice I send
        rule->Add(ul);
        nrHelper->ActivateDedicatedQosFlow(ueDevs.Get(self), voiceFlow, rule); // dedicated GBR flow (like a dedicated bearer) for this UE
    }

    // --- Web browsing: 3GPP HTTP over TCP, Non-GBR flow -------------------------------------
    // 3GPP model of a person browsing: ask for a page, then its embedded objects (images...),
    // then read it for a random time before the next click. Bursty traffic over TCP
    for (uint32_t h = 0; h < remoteHosts.GetN(); ++h) // one web server on each remote host
    {
        ThreeGppHttpServerHelper httpServer(InetSocketAddress(remoteHostAddr[h], httpPort)); // server listening on 10.<h+1>.0.2:80
        ApplicationContainer app = httpServer.Install(remoteHosts.Get(h));
        app.Get(0)->GetObject<ThreeGppHttpServer>()->SetMtuSize(1460); // TCP segments of 1460 B (+40 B TCP/IP = 1500 B)
        serverApps.Add(app);
    }

    const bool saturate = DataRate(satRate).GetBitRate() > 0; // the extra load is only added with --satRate > 0
    NrQosFlow webFlow(NrQosFlow::NGBR_VIDEO_TCP_PREMIUM); // 5QI 8: Non-GBR (no reserved rate), TCP traffic, delay budget 300 ms
    for (uint32_t ue = 2; ue < staticUeNodes.GetN(); ++ue) // the web UEs: UE2, UE3, UE4, UE5
    {
        uint32_t host = (ue < 4) ? 0 : 1; // UE2, UE3 -> host 0, UE4, UE5 -> host 1

        ThreeGppHttpClientHelper httpClient(InetSocketAddress(remoteHostAddr[host], httpPort)); // the "browser", pointed at its server
        clientApps.Add(httpClient.Install(ueNodes.Get(ue)));

        Ptr<NrQosRule> rule = Create<NrQosRule>();
        NrQosRule::PacketFilter http;
        http.remotePortStart = http.remotePortEnd = httpPort; // port 80 on the server side: requests (UL) and pages (DL)
        rule->Add(http);                                      // the UE port is random, so only the server port is used

        if (saturate)
        {
            // Extra UDP downlink load in the same Non-GBR flow (and BWP) as the web traffic
            UdpServerHelper satServer(satPort);                   // receiver on the web UE, port 4000
            serverApps.Add(satServer.Install(ueNodes.Get(ue)));

            const uint32_t satPacketSize = 1400;                  // big packets, close to the MTU [B]
            double pktPerSec = DataRate(satRate).GetBitRate() / (8.0 * satPacketSize); // packets per second to reach satRate (150 Mbps -> ~13400)
            UdpClientHelper satClient(ueIfaces.GetAddress(ue), satPort); // sender towards this UE
            satClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF)); // no limit
            satClient.SetAttribute("PacketSize", UintegerValue(satPacketSize));
            satClient.SetAttribute("Interval", TimeValue(Seconds(1.0 / pktPerSec))); // time between packets that gives exactly satRate
            clientApps.Add(satClient.Install(remoteHosts.Get(host))); // the sender runs on the same remote host as the web server

            NrQosRule::PacketFilter sat;
            sat.localPortStart = sat.localPortEnd = satPort; // packets arriving at port 4000 of the UE
            rule->Add(sat); // added to the web rule: same 5QI 8 flow, so same BWP as the web traffic
        }
        nrHelper->ActivateDedicatedQosFlow(ueDevs.Get(ue), webFlow, rule); // dedicated Non-GBR flow for this web UE
    }

    // --- Mobile UE: 2 Mbps UDP CBR downlink stream from RemoteHost0, Non-GBR flow -----------
    // Constant traffic during the whole run, so the handover of UE6 can be seen in the results
    {   // the braces only limit the scope, so the names rule and dl can be used again here
        UdpServerHelper mobileServer(mobilePort);                    // receiver on UE6, port 6000
        serverApps.Add(mobileServer.Install(ueNodes.Get(mobileUe)));

        UdpClientHelper mobileClient(ueIfaces.GetAddress(mobileUe), mobilePort); // sender towards the IP of UE6
        mobileClient.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF)); // no limit
        mobileClient.SetAttribute("PacketSize", UintegerValue(1000));       // 1000 B per packet
        mobileClient.SetAttribute("Interval", TimeValue(MilliSeconds(4))); // 1000 B / 4 ms = 2 Mbps
        clientApps.Add(mobileClient.Install(remoteHosts.Get(0)));           // sent from RemoteHost0 (downlink only)

        NrQosFlow mobileFlow(NrQosFlow::NGBR_LOW_LAT_EMBB); // 5QI 80: Non-GBR low latency eMBB (5G only), goes to BWP2
        Ptr<NrQosRule> rule = Create<NrQosRule>();
        NrQosRule::PacketFilter dl;
        dl.localPortStart = dl.localPortEnd = mobilePort; // packets arriving at port 6000 of UE6
        rule->Add(dl);
        nrHelper->ActivateDedicatedQosFlow(ueDevs.Get(mobileUe), mobileFlow, rule); // dedicated flow, it follows UE6 in the handover
    }

    serverApps.Start(Seconds(appStart));        // receivers ready at 1 s, when every UE has finished attaching
    clientApps.Start(Seconds(appStart));        // senders start at the same time
    serverApps.Stop(Seconds(simTime));          // receivers listen until the end
    clientApps.Stop(Seconds(simTime - 0.2));    // senders stop 0.2 s earlier, so the last packets still arrive and are not counted as lost
    // ----- end of block 8 -----

    // ==========================================================================================
    // BLOCK 9 - Measurement probes
    // Connects the trace sinks of block 1 to the RRC of every UE and installs FlowMonitor on
    // the remote hosts and the UEs to measure every IP flow end to end.
    // ==========================================================================================
    for (uint32_t i = 0; i < ueDevs.GetN(); ++i)
    {
        Ptr<NrUeRrc> rrc = DynamicCast<NrUeNetDevice>(ueDevs.Get(i))->GetRrc();
        rrc->TraceConnectWithoutContext("StateTransition", MakeCallback(&UeStateTransition));
        rrc->TraceConnectWithoutContext("RandomAccessSuccessful",
                                        MakeCallback(&UeRandomAccessSuccessful));
        rrc->TraceConnectWithoutContext("ConnectionEstablished",
                                        MakeCallback(&UeConnectionEstablished));
        rrc->TraceConnectWithoutContext("HandoverStart", MakeCallback(&UeHandoverStart));
        rrc->TraceConnectWithoutContext("HandoverEndOk", MakeCallback(&UeHandoverEndOk));
    }

    // RSRP/RSRQ of the moving UE, measured on BWP0 (the handover only uses BWP0 measurements)
    if (!rem)
    {
        for (uint32_t g = 0; g < gnbNodes.GetN(); ++g)
        {
            g_gnbPositions.push_back(gnbNodes.Get(g)->GetObject<MobilityModel>()->GetPosition());
        }
        g_ue6MeasFile.open("Ue6Measurements.txt"); // written in the results folder
        g_ue6MeasFile << "Time(s)\tx(m)\tdistGnb0(m)\tdistGnb1(m)\tCellId\tisServing\tRNTI\tRSRP(dBm)\tRSRQ(dB)\n";
        DynamicCast<NrUeNetDevice>(ueDevs.Get(mobileUe))
            ->GetPhy(0)
            ->TraceConnectWithoutContext("ReportUeMeasurements", MakeCallback(&Ue6Measurement));
    }

    // Delay of every received packet/object, per UE and traffic type (written in block 12)
    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        std::string ue = g_ueNames[DynamicCast<NrUeNetDevice>(ueDevs.Get(i))->GetImsi()];
        g_ipNames[ueIfaces.GetAddress(i)] = ue;
        Ptr<Node> node = ueNodes.Get(i);
        for (uint32_t a = 0; a < node->GetNApplications(); ++a)
        {
            Ptr<Application> app = node->GetApplication(a);
            if (auto udp = DynamicCast<UdpServer>(app)) // receiver of a UDP flow: the port says which one
            {
                UintegerValue port;
                udp->GetAttribute("Port", port);
                std::string traffic = (port.Get() == voicePort)  ? "voice DL (received)"
                                      : (port.Get() == satPort)  ? "saturating UDP DL"
                                                                 : "mobile stream DL";
                udp->TraceConnectWithoutContext("RxWithAddresses",
                                                MakeBoundCallback(&UdpRxDelay, ue, traffic));
            }
            else if (auto http = DynamicCast<ThreeGppHttpClient>(app)) // web browser of this UE
            {
                http->TraceConnectWithoutContext("RxDelay", MakeBoundCallback(&HttpClientRxDelay, ue));
            }
        }
    }
    for (uint32_t h = 0; h < remoteHosts.GetN(); ++h) // web servers: delay of the requests (uplink)
    {
        Ptr<Node> host = remoteHosts.Get(h);
        for (uint32_t a = 0; a < host->GetNApplications(); ++a)
        {
            if (auto server = DynamicCast<ThreeGppHttpServer>(host->GetApplication(a)))
            {
                server->TraceConnectWithoutContext("RxDelay", MakeCallback(&HttpServerRxDelay));
            }
        }
    }

    FlowMonitorHelper flowmonHelper;
    NodeContainer endpoints;
    endpoints.Add(remoteHosts);
    endpoints.Add(ueNodes);
    Ptr<FlowMonitor> monitor = flowmonHelper.Install(endpoints);
    // ----- end of block 9 -----

    // ==========================================================================================
    // BLOCK 10 - Radio environment map or NR traces (task 2.5)
    // With --rem=1 the program only draws the SNR, SINR and interference map of one BWP over
    // the whole area. Otherwise it is a normal run and the NR traces of the PHY, MAC, RLC and
    // PDCP layers and the control messages are written to files.
    // ==========================================================================================
    Ptr<NrRadioEnvironmentMapHelper> remHelper;
    if (rem)
    {
        remHelper = CreateObject<NrRadioEnvironmentMapHelper>();
        remHelper->SetRemMode(NrRadioEnvironmentMapHelper::COVERAGE_AREA);
        remHelper->SetMinX(origin.x - 100.0);               // map 100 m around the two gNBs
        remHelper->SetMaxX(origin.x + gnbDistance + 100.0);
        remHelper->SetResX(100);
        remHelper->SetMinY(origin.y - 100.0);
        remHelper->SetMaxY(origin.y + 100.0);
        remHelper->SetResY(100);
        remHelper->SetZ(1.5);
        remHelper->SetSimTag("bwp" + std::to_string(remBwpId));
        remHelper->CreateRem(gnbDevs, ueDevs.Get(0), remBwpId);
        std::cout << "Generating the REM of BWP" << remBwpId
                  << ", the simulation stops when the map is ready" << std::endl;
    }
    else
    {
        // NR traces (only the useful ones, EnableTraces() would also write duplicates)
        nrHelper->EnableDlDataPhyTraces();  // DlDataSinr.txt, RxPacketTrace.txt (DL)
        nrHelper->EnableUlPhyTraces();      // RxPacketTrace.txt (UL)
        nrHelper->EnableDlMacSchedTraces(); // NrDlMacStats.txt
        nrHelper->EnableUlMacSchedTraces(); // NrUlMacStats.txt
        nrHelper->EnableRlcE2eTraces();     // NrDlRlcStatsE2E.txt, NrUlRlcStatsE2E.txt
        nrHelper->EnablePdcpE2eTraces();    // NrDlPdcpStatsE2E.txt, NrUlPdcpStatsE2E.txt
        nrHelper->EnableGnbPhyCtrlMsgsTraces(); // control messages (8 *CtrlMsgsTrace.txt files)
        nrHelper->EnableUePhyCtrlMsgsTraces();
        nrHelper->EnableGnbMacCtrlMsgsTraces();
        nrHelper->EnableUeMacCtrlMsgsTraces();
        Simulator::Schedule(Seconds(1.0), &PrintProgress, simTime);
    }
    // ----- end of block 10 -----

    // ==========================================================================================
    // BLOCK 10b - NetAnim animation
    // Writes mobile-anim.xml, a map of all the nodes (gNBs, UEs, core, remote hosts) and the
    // wired links between them, that can be opened and played in the NetAnim application.
    // NetAnim does not know the NR devices, so the radio link UE-gNB is not drawn, only the
    // UE positions (UE6 moves). Not done with --rem=1, because then nothing is simulated.
    // ==========================================================================================
    std::unique_ptr<AnimationInterface> anim; // must stay alive until the end of Simulator::Run()
    if (netanim && !rem)
    {
        // The core nodes and the remote hosts have no position, so they are placed by hand above
        // the radio part, centred between the two gNBs (in NetAnim y grows downwards, so a
        // smaller y is higher on the map). All the values are positive, so they are on the grid.
        // This must be done before the AnimationInterface is created, which saves the positions
        Ptr<Node> sgw = epcHelper->GetSgwNode();
        Ptr<Node> mme = NodeList::GetNode(pgw->GetId() + 2); // created right after PGW and SGW, no getter for it
        const double midX = origin.x + gnbDistance / 2.0;    // x in the middle of the two gNBs (150)
        AnimationInterface::SetConstantPosition(remoteHosts.Get(0), midX - 60.0, 10.0); // RemoteHost0 (90,10)
        AnimationInterface::SetConstantPosition(remoteHosts.Get(1), midX + 60.0, 10.0); // RemoteHost1 (210,10)
        AnimationInterface::SetConstantPosition(pgw, midX, 45.0);                       // PGW below the hosts (SGi)
        AnimationInterface::SetConstantPosition(sgw, midX, 80.0);                       // SGW between PGW and gNBs (S5)
        AnimationInterface::SetConstantPosition(mme, midX + 60.0, 80.0);                // MME next to the SGW (S11)

        anim = std::make_unique<AnimationInterface>("mobile-anim.xml"); // written in the results folder
        anim->SetMobilityPollInterval(MilliSeconds(500)); // UE6 position saved every 0.5 s (its movement)
        anim->EnablePacketMetadata(false);                // no packet details, keeps the file small
        anim->SetMaxPktsPerTraceFile(500000);             // enough packets for the whole run in one file

        // Names, colours (R, G, B) and sizes of every node
        for (uint32_t i = 0; i < gnbNodes.GetN(); ++i)
        {
            anim->UpdateNodeDescription(gnbNodes.Get(i), "gNB" + std::to_string(i)); // label shown on the map
            anim->UpdateNodeColor(gnbNodes.Get(i), 255, 0, 0);                        // red
            anim->UpdateNodeSize(gnbNodes.Get(i), 8.0, 8.0);                          // bigger than the UEs
        }
        for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
        {
            uint64_t imsi = DynamicCast<NrUeNetDevice>(ueDevs.Get(i))->GetImsi();
            anim->UpdateNodeDescription(ueNodes.Get(i), g_ueNames[imsi]); // same names as the printout ("UE2-web")
            if (i < 2)
            {
                anim->UpdateNodeColor(ueNodes.Get(i), 0, 160, 0); // green: voice UEs
            }
            else if (i == mobileUe)
            {
                anim->UpdateNodeColor(ueNodes.Get(i), 255, 140, 0); // orange: mobile UE
            }
            else
            {
                anim->UpdateNodeColor(ueNodes.Get(i), 0, 0, 255); // blue: web UEs
            }
            anim->UpdateNodeSize(ueNodes.Get(i), 5.0, 5.0);
        }
        for (uint32_t i = 0; i < remoteHosts.GetN(); ++i)
        {
            anim->UpdateNodeDescription(remoteHosts.Get(i), "RemoteHost" + std::to_string(i));
            anim->UpdateNodeColor(remoteHosts.Get(i), 128, 0, 128); // purple: Internet side
            anim->UpdateNodeSize(remoteHosts.Get(i), 6.0, 6.0);
        }
        anim->UpdateNodeDescription(pgw, "PGW");
        anim->UpdateNodeDescription(sgw, "SGW");
        anim->UpdateNodeDescription(mme, "MME");
        for (Ptr<Node> core : {pgw, sgw, mme})
        {
            anim->UpdateNodeColor(core, 100, 100, 100); // grey: core network
            anim->UpdateNodeSize(core, 6.0, 6.0);
        }
        // The lines (SGi, S5, S11, S1-U, X2) are drawn by NetAnim itself, because they are p2p links
    }
    // ----- end of block 10b -----

    // ==========================================================================================
    // BLOCK 11 - Run
    // Everything above only built the network. Here the simulation clock starts and ns-3
    // processes all the events (packets, scheduling, handover, traces) until simTime.
    // ==========================================================================================
    std::cout << "================ Simulation (" << simTime << " s) ================" << std::endl;
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();
    // ----- end of block 11 -----

    // ==========================================================================================
    // BLOCK 12 - Results and cleanup
    // Reads the FlowMonitor statistics and prints, for every flow, the throughput, mean delay,
    // jitter and packet loss, plus the number of handovers. Saves flowmon.xml and frees memory.
    // ==========================================================================================
    if (!rem)
    {
        monitor->CheckForLostPackets();
        Ptr<Ipv4FlowClassifier> classifier =
            DynamicCast<Ipv4FlowClassifier>(flowmonHelper.GetClassifier());

        std::cout << "================ Flow statistics ================" << std::endl;
        std::cout << std::fixed << std::setprecision(3);
        for (const auto& [flowId, st] : monitor->GetFlowStats())
        {
            Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(flowId);

            std::string kind = "other";
            if (t.destinationPort == voicePort)
            {
                kind = "voice (GBR)";
            }
            else if (t.destinationPort == httpPort || t.sourcePort == httpPort)
            {
                kind = "web (NGBR)";
            }
            else if (t.destinationPort == satPort)
            {
                kind = "saturating UDP (NGBR)";
            }
            else if (t.destinationPort == mobilePort)
            {
                kind = "mobile UE (NGBR)";
            }

            double duration = (st.timeLastRxPacket - st.timeFirstTxPacket).GetSeconds();
            double thrMbps = duration > 0 ? st.rxBytes * 8.0 / duration / 1e6 : 0.0;
            double delayMs = st.rxPackets > 0 ? st.delaySum.GetSeconds() * 1e3 / st.rxPackets : 0.0;
            double jitterMs =
                st.rxPackets > 1 ? st.jitterSum.GetSeconds() * 1e3 / (st.rxPackets - 1) : 0.0;
            double lossPct =
                st.txPackets > 0 ? 100.0 * (st.txPackets - st.rxPackets) / st.txPackets : 0.0;

            std::cout << "Flow " << flowId << " [" << kind << "] " << t.sourceAddress << ":"
                      << t.sourcePort << " -> " << t.destinationAddress << ":"
                      << t.destinationPort << (t.protocol == 6 ? " TCP" : " UDP") << "\n"
                      << "  Tx / Rx packets : " << st.txPackets << " / " << st.rxPackets << "\n"
                      << "  Throughput      : " << thrMbps << " Mbps\n"
                      << "  Mean delay      : " << delayMs << " ms\n"
                      << "  Mean jitter     : " << jitterMs << " ms\n"
                      << "  Packet loss     : " << lossPct << " %\n";
        }
        std::cout << "Completed handovers: " << g_handoverCount << std::endl;
        monitor->SerializeToXmlFile("flowmon.xml", true, true);

        // Average delay of each UE over time, per traffic type and 100 ms window
        std::ofstream delayFile("DelayOverTime.txt");
        delayFile << "WindowStart(s)\tUE\tTraffic\tPackets\tMeanDelay(ms)\tMaxDelay(ms)\n";
        for (const auto& [key, bin] : g_delayBins)
        {
            const auto& [ue, traffic, window] = key;
            delayFile << window * g_delayWindow << "\t" << ue << "\t" << traffic << "\t" << bin.n
                      << "\t" << bin.sumMs / bin.n << "\t" << bin.maxMs << "\n";
        }
    }

    std::cout << "Results stored in " << std::filesystem::current_path().string() << std::endl;
    Simulator::Destroy();
    return 0;
    // ----- end of block 12 -----
}
