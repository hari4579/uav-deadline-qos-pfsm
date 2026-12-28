// Copyright (c) 2022 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only

/**
 * @ingroup examples
 * @file cttc-nr-multi-flow-qos-sched.cc
 * @brief This example allows testing the performance of the QoS scheduler
 *        (nr-mac-scheduler-ofdma/tdma-qos) in conjunction with the LC QoS
 *        scheduler versus other schedulers, such as the RR and PF in
 *        conjunction with the LC RR scheduler.
 *        The example has been designed to test the E2E delay and throughput
 *        in a single-cell scenario with 2 UEs, where 1 UE has a NON-GBR flow
 *        and the other UE has 2 flows. One NON-GBR flow, and 1 DC-GBR with
 *        its gbr requirements set (erabGuaranteedBitRate).
 *
 * \code{.unparsed}
$ ./ns3 run "cttc-nr-multi-flow-qos-sched --PrintHelp"
    \endcode
 *
 */

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/buildings-module.h"
#include "ns3/config-store-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-apps-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/nr-module.h"
#include "ns3/nr-gnb-net-device.h"
#include "ns3/nr-mac-scheduler-ns3.h"
#include "ns3/point-to-point-module.h"

using namespace ns3;

static void
SetUavLcPolicy(Ptr<NrMacSchedulerNs3> scheduler,
               NrMacSchedulerLcPolicyState state,
               std::string stateName)
{
    NS_ABORT_MSG_IF(scheduler == nullptr,
                    "UAV LC scheduler pointer is null");

    scheduler->SetLcSchedPolicyState(state);

    std::cout << "[PFSM-TEST] t="
              << Simulator::Now().GetMilliSeconds()
              << " ms, state=" << stateName << std::endl;
}

NS_LOG_COMPONENT_DEFINE("CttcNrSimpleQosSched");

int
main(int argc, char* argv[])
{
    /*
     * Variables that represent the parameters we will accept as input by the
     * command line. Each of them is initialized with a default value, and
     * possibly overridden below when command-line arguments are parsed.
     */
    // Scenario parameters (that we will use inside this script):
    uint16_t gNbNum = 1;
    uint16_t ueNumPergNb = 2;
    bool logging = false;

    // Simulation parameters. Please don't use double to indicate seconds; use
    // ns-3 Time values which use integers to avoid portability issues.
    Time simTime = MilliSeconds(1000);
    Time udpAppStartTime = MilliSeconds(400);

    // NR parameters. We will take the input from the command line, and then we
    // will pass them inside the NR module.
    uint16_t numerology = 0;
    double centralFrequency = 4e9;
    double bandwidth = 10e6;
    double videoRateMultiplier = 1.0;
    double totalTxPower = 43;
    

    bool enableOfdma = false;
    std::string schedulerType = "PF";
    bool enableQoSLcScheduler = false;

    uint8_t priorityTrafficScenario = 0; // default is saturation

    uint16_t mcsTable = 2;

    bool enablePdcpDiscarding = false;
    uint32_t discardTimerMs = 0;

    bool enableNrHelperTraces = false;
    bool enableQosTrafficTraces = true;
    // Where we will store the output files.
    std::string simTag = "default";
    std::string outputDir = "./";

    /*
     * From here, we instruct the ns3::CommandLine class of all the input parameters
     * that we may accept as input, as well as their description, and the storage
     * variable.
     */
    CommandLine cmd;

    cmd.AddValue("gNbNum", "The number of gNbs in multiple-ue topology", gNbNum);
    cmd.AddValue("ueNumPergNb", "The number of UE per gNb in multiple-ue topology", ueNumPergNb);
    cmd.AddValue("logging", "Enable logging", logging);
    cmd.AddValue("priorityTrafficScenario",
                 "The traffic scenario for the case of priority. Can be 0: saturation"
                 "or 1: medium-load",
                 priorityTrafficScenario);
    cmd.AddValue("simTime", "Simulation time", simTime);
    cmd.AddValue("numerology", "The numerology to be used", numerology);
    cmd.AddValue("centralFrequency", "The system frequency to be used", centralFrequency);
    
    cmd.AddValue("videoRateMultiplier",
             "Multiplier for the offered video traffic load",
             videoRateMultiplier);

    cmd.AddValue("totalTxPower",
                 "total tx power that will be proportionally assigned to"
                 " bands, CCs and bandwidth parts depending on each BWP bandwidth ",
                 totalTxPower);
    cmd.AddValue("simTag",
                 "tag to be appended to output filenames to distinguish simulation campaigns",
                 simTag);
    cmd.AddValue("outputDir", "directory where to store simulation results", outputDir);
    cmd.AddValue("enableOfdma",
                 "If set to true it enables Ofdma scheduler. Default value is false (Tdma)",
                 enableOfdma);
    cmd.AddValue("schedulerType",
                 "PF: Proportional Fair (default), RR: Round-Robin, Qos",
                 schedulerType);
    cmd.AddValue("enableQoSLcScheduler",
                 "If set to true, it enables the QoS LC scheduler. Default is RR (false)",
                 enableQoSLcScheduler);
    cmd.AddValue("enableNrHelperTraces",
                 "If true, it enables the generation of the NrHelper traces, otherwise"
                 "NrHelper traces will not be generated. Default value is false",
                 enableNrHelperTraces);
    cmd.AddValue("enableQosTrafficTraces",
                 "If true, it enables the generation of the the Delay and Throughput"
                 "traces, otherwise these traces will not be generated. Default value is true",
                 enableQosTrafficTraces);
    cmd.AddValue("enablePdcpDiscarding",
                 "Whether to enable PDCP TX discarding",
                 enablePdcpDiscarding);
    cmd.AddValue("discardTimerMs",
                 "Discard timer value in milliseconds to use for all the flows",
                 discardTimerMs);

    cmd.Parse(argc, argv);
    if (videoRateMultiplier <= 0.0)
{
    NS_FATAL_ERROR("videoRateMultiplier must be greater than zero");
}

    // enable logging or not
    if (logging)
    {
        auto logLevel1 =
            (LogLevel)(LOG_PREFIX_FUNC | LOG_PREFIX_TIME | LOG_PREFIX_NODE | LOG_LEVEL_INFO);
        LogComponentEnable("NrMacSchedulerNs3", logLevel1);
        LogComponentEnable("NrMacSchedulerTdma", logLevel1);
    }

    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));
    Config::SetDefault("ns3::NrRlcUm::EnablePdcpDiscarding", BooleanValue(enablePdcpDiscarding));
    Config::SetDefault("ns3::NrRlcUm::DiscardTimerMs", UintegerValue(discardTimerMs));

    /*
     * Create the scenario. In our examples, we heavily use helpers that setup
     * the gnbs and ue following a pre-defined pattern. Please have a look at the
     * GridScenarioHelper documentation to see how the nodes will be distributed.
     */
    GridScenarioHelper gridScenario;
    gridScenario.SetRows(1);
    gridScenario.SetColumns(gNbNum);
    gridScenario.SetHorizontalBsDistance(5.0);
    gridScenario.SetVerticalBsDistance(5.0);
    gridScenario.SetBsHeight(1.5);
    gridScenario.SetUtHeight(1.5);
    // must be set before BS number
    gridScenario.SetSectorization(GridScenarioHelper::SINGLE);
    gridScenario.SetBsNumber(gNbNum);
    gridScenario.SetUtNumber(ueNumPergNb * gNbNum);
    gridScenario.SetScenarioHeight(3); // Create a 3x3 scenario where the UE will
    gridScenario.SetScenarioLength(3); // be distributed.
    gridScenario.CreateScenario();

    uint32_t udpPacketSize1;
    uint32_t udpPacketSize2;
    uint32_t lambda1 = 1000;
    uint32_t lambda2 = 1000;

    if (priorityTrafficScenario == 0) // saturation
    {
        udpPacketSize1 = 3000;
        udpPacketSize2 = 3000;
    }
    else if (priorityTrafficScenario == 1) // medium-load
    {
        udpPacketSize1 = 3000;
        udpPacketSize2 = 1252;
    }
    else
    {
        NS_ABORT_MSG("The priorityTrafficScenario chosen is not correct. "
                     "Please choose among 0: saturation and 1: medium-load");
    }

    /*
     * Create two different NodeContainer for the different traffic type.
     * In ueLowLat we will put the UEs that will receive low-latency traffic,
     * while in ueVoice we will put the UEs that will receive the voice traffic.
     */
    NodeContainer ue1flowContainer;
    NodeContainer ue2flowsContainer;

    for (uint32_t j = 0; j < gridScenario.GetUserTerminals().GetN(); ++j)
    {
        Ptr<Node> ue = gridScenario.GetUserTerminals().Get(j);

        j % 2 == 0 ? ue1flowContainer.Add(ue) : ue2flowsContainer.Add(ue);
    }

    if (priorityTrafficScenario == 1)
    {
        lambda1 = 1000 / ue1flowContainer.GetN();
        lambda2 = 1000 / ue2flowsContainer.GetN();
    }

    // setup the nr simulation
    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<IdealBeamformingHelper> idealBeamformingHelper = CreateObject<IdealBeamformingHelper>();
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();

    // Put the pointers inside nrHelper
    nrHelper->SetBeamformingHelper(idealBeamformingHelper);
    nrHelper->SetEpcHelper(nrEpcHelper);
    nrEpcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));

    std::stringstream scheduler;
    std::string subType;

    subType = !enableOfdma ? "Tdma" : "Ofdma";
    scheduler << "ns3::NrMacScheduler" << subType << schedulerType;
    std::cout << "Scheduler: " << scheduler.str() << std::endl;
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName(scheduler.str()));

    if (enableQoSLcScheduler)
    {
        nrHelper->SetSchedulerAttribute("SchedLcAlgorithmType",
                                        TypeIdValue(NrMacSchedulerLcQos::GetTypeId()));
    }

    // Error Model: gNB and UE with same spectrum error model.
    std::string errorModel = "ns3::NrEesmIrT" + std::to_string(mcsTable);
    nrHelper->SetDlErrorModel(errorModel);
    nrHelper->SetUlErrorModel(errorModel);

    // Both DL and UL AMC will have the same model behind.
    nrHelper->SetGnbDlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetGnbUlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));

    // Beamforming method
    idealBeamformingHelper->SetAttribute("BeamformingMethod",
                                         TypeIdValue(DirectPathBeamforming::GetTypeId()));

    // Antennas for all the UEs
    nrHelper->SetUeAntennaAttribute("NumRows", UintegerValue(1));
    nrHelper->SetUeAntennaAttribute("NumColumns", UintegerValue(1));
    nrHelper->SetUeAntennaAttribute("AntennaElement",
                                    PointerValue(CreateObject<IsotropicAntennaModel>()));

    // Antennas for all the gNbs
    nrHelper->SetGnbAntennaAttribute("NumRows", UintegerValue(1));
    nrHelper->SetGnbAntennaAttribute("NumColumns", UintegerValue(1));
    nrHelper->SetGnbAntennaAttribute("AntennaElement",
                                     PointerValue(CreateObject<IsotropicAntennaModel>()));

    /*
     * Setup the configuration of the spectrum. One operation band is deployed
     * with 1 component carrier (CC), automatically generated by the ccBwpManager
     */
    BandwidthPartInfoPtrVector allBwps;
    CcBwpCreator ccBwpCreator;
    OperationBandInfo band;
    const uint8_t numOfCcs = 1;

    /*
     * The configured spectrum division for TDD is:
     *
     * |----Band1----|
     * |-----CC1-----|
     * |-----BWP1----|
     */

    // Create the configuration for the CcBwpHelper. SimpleOperationBandConf creates
    // a single BWP per CC
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency, bandwidth, numOfCcs);

    bandConf.m_numBwp = 1;
    // By using the configuration created, it is time to make the operation band
    band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);
    // Create the channel helper for the spectrum configuration
    Ptr<NrChannelHelper> channelHelper = CreateObject<NrChannelHelper>();
    // Set the spectrum channel
    channelHelper->ConfigureFactories("UMi", "LOS", "ThreeGpp");
    // Set shadowing and update period
    channelHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    // Set and create the channel for the band with only the propagation model
    channelHelper->AssignChannelsToBands({band}, NrChannelHelper::INIT_PROPAGATION);
    allBwps = CcBwpCreator::GetAllBwps({band});

    double x = pow(10, totalTxPower / 10);

    Packet::EnableChecking();
    Packet::EnablePrinting();

    uint32_t bwpIdUe1 = 0;
    uint32_t bwpIdUe2Flow1 = 0;
    uint32_t bwpIdUe2Flow2 = 0;

    // gNb routing between QoS flow and bandwidh part
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpIdUe1));
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(bwpIdUe2Flow1));
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("DGBR_INTER_SERV_87",
                                                 UintegerValue(bwpIdUe2Flow2));

    /*
     * We have configured the attributes we needed. Now, install and get the pointers
     * to the NetDevices, which contains all the NR stack:
     */
    NetDeviceContainer gnbNetDev =
        nrHelper->InstallGnbDevice(gridScenario.GetBaseStations(), allBwps);
    NetDeviceContainer ue1flowNetDev = nrHelper->InstallUeDevice(ue1flowContainer, allBwps);
    NetDeviceContainer ue2flowsNetDev = nrHelper->InstallUeDevice(ue2flowsContainer, allBwps);

    NetDeviceContainer ueNetDevs;
    ueNetDevs.Add(ue1flowNetDev);
    ueNetDevs.Add(ue2flowsNetDev);
    nrHelper->AssignStreams({.scenario = &gridScenario, .gnbDevs = gnbNetDev, .ueDevs = ueNetDevs});

    NrHelper::GetGnbPhy(gnbNetDev.Get(0), 0)->SetAttribute("Numerology", UintegerValue(numerology));
    NrHelper::GetGnbPhy(gnbNetDev.Get(0), 0)->SetAttribute("TxPower", DoubleValue(10 * log10(x)));

    // Runtime LC policy test: use the existing scheduler instance.
    if (enableQoSLcScheduler)
    {
        Ptr<NrGnbNetDevice> gnb =
            DynamicCast<NrGnbNetDevice>(gnbNetDev.Get(0));

        NS_ABORT_MSG_IF(gnb == nullptr,
                        "Could not cast gNB NetDevice");

        Ptr<NrMacSchedulerNs3> lcScheduler =
            DynamicCast<NrMacSchedulerNs3>(gnb->GetScheduler(0));

        NS_ABORT_MSG_IF(lcScheduler == nullptr,
                        "Could not retrieve NrMacSchedulerNs3");

        SetUavLcPolicy(
            lcScheduler,
            NrMacSchedulerLcPolicyState::NORMAL,
            "NORMAL");

        Simulator::Schedule(
            MilliSeconds(600),
            &SetUavLcPolicy,
            lcScheduler,
            NrMacSchedulerLcPolicyState::CONTROL_PRIORITY,
            "CONTROL_PRIORITY");

        Simulator::Schedule(
            MilliSeconds(800),
            &SetUavLcPolicy,
            lcScheduler,
            NrMacSchedulerLcPolicyState::NORMAL,
            "NORMAL");
    }

    // create the internet and install the IP stack on the UEs
    // get SGW/PGW and create a single RemoteHost
    auto [remoteHost, remoteHostIpv4Address] =
        nrEpcHelper->SetupRemoteHost("100Gb/s", 2500, Seconds(0.000));

    InternetStackHelper internet;

    internet.Install(gridScenario.GetUserTerminals());

    Ipv4InterfaceContainer ue1FlowIpIface;
    Ipv4InterfaceContainer ue2FlowsIpIface;
    ue1FlowIpIface = nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ue1flowNetDev));
    ue2FlowsIpIface = nrEpcHelper->AssignUeIpv4Address(NetDeviceContainer(ue2flowsNetDev));

// Configure default routes for all UEs through the EPC gateway.
Ipv4StaticRoutingHelper ipv4RoutingHelper;

for (uint32_t i = 0; i < gridScenario.GetUserTerminals().GetN(); ++i)
{
    Ptr<Node> ue = gridScenario.GetUserTerminals().Get(i);

    Ptr<Ipv4StaticRouting> ueStaticRouting =
        ipv4RoutingHelper.GetStaticRouting(ue->GetObject<Ipv4>());

    ueStaticRouting->SetDefaultRoute(
        nrEpcHelper->GetUeDefaultGatewayAddress(), 1);
}


    // attach UEs to the closest gNB
    nrHelper->AttachToClosestGnb(ue1flowNetDev, gnbNetDev);
    nrHelper->AttachToClosestGnb(ue2flowsNetDev, gnbNetDev);

    /*
     * Traffic part. Install two kind of traffic: low-latency and voice, each
     * identified by a particular source port.
     */
 
/*
 * UAV traffic model:
 *   Video:   RemoteHost -> UAV (Downlink)
 *   Control: UAV -> RemoteHost (Uplink)
 *
 * Four UAVs, each with one video flow and one control flow.
 */

const uint16_t videoPort = 5000;
const uint16_t controlPort = 6000;
const uint16_t backgroundPort = 7000;

// Application traffic parameters
const uint32_t videoPacketSize = 1200;
const uint32_t controlPacketSize = 64;
const uint32_t backgroundPacketSize = 1200;
const Time backgroundInterval = NanoSeconds(500000);

const Time videoInterval =
    NanoSeconds(static_cast<int64_t>(1000000.0 / videoRateMultiplier));    // 1 packet/ms
const Time controlInterval = MilliSeconds(20); // 50 packets/s

ApplicationContainer serverApps;
ApplicationContainer clientApps;

// Video receivers: one server on every UE
UdpServerHelper videoServer(videoPort);
serverApps.Add(videoServer.Install(gridScenario.GetUserTerminals()));

// Control receiver: one server on the remote host
UdpServerHelper controlServer(controlPort);
serverApps.Add(controlServer.Install(remoteHost));

// Background uplink receiver on the remote host
UdpServerHelper backgroundServer(backgroundPort);
serverApps.Add(backgroundServer.Install(remoteHost));

// Video QoS: downlink
NrQosFlow videoQos(NrQosFlow::NGBR_LOW_LAT_EMBB);

Ptr<NrQosRule> videoRule = Create<NrQosRule>();

NrQosRule::PacketFilter videoFilter;
videoFilter.localPortStart = videoPort;
videoFilter.localPortEnd = videoPort;
videoFilter.direction = NrQosRule::DOWNLINK;

videoRule->Add(videoFilter);

// Control QoS: uplink delay-critical GBR
NrGbrQosInformation controlQosInfo;
controlQosInfo.gbrUl = 25600; // 25.6 kbps per UAV

NrQosFlow controlQos(
    NrQosFlow::DGBR_INTER_SERV_87, controlQosInfo);

Ptr<NrQosRule> controlRule = Create<NrQosRule>();

NrQosRule::PacketFilter controlFilter;
controlFilter.remotePortStart = controlPort;
controlFilter.remotePortEnd = controlPort;
controlFilter.direction = NrQosRule::UPLINK;

controlRule->Add(controlFilter);

// Background uplink QoS: non-GBR 5QI 9
NrQosFlow backgroundQos(NrQosFlow::NGBR_VIDEO_TCP_DEFAULT);

Ptr<NrQosRule> backgroundRule = Create<NrQosRule>();

NrQosRule::PacketFilter backgroundFilter;
backgroundFilter.remotePortStart = backgroundPort;
backgroundFilter.remotePortEnd = backgroundPort;
backgroundFilter.direction = NrQosRule::UPLINK;

backgroundRule->Add(backgroundFilter);

// Install video and control applications for every UE.
auto installUavTraffic =
    [&](NodeContainer& ueNodes,
        NetDeviceContainer& ueDevices,
        Ipv4InterfaceContainer& ueInterfaces)
{
    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        Ptr<Node> ue = ueNodes.Get(i);
        Ptr<NetDevice> ueDevice = ueDevices.Get(i);

        Ipv4Address ueAddress = ueInterfaces.GetAddress(i);

        // Downlink video client on remote host
        UdpClientHelper videoClient;

        videoClient.SetAttribute(
            "MaxPackets", UintegerValue(0xFFFFFFFF));

        videoClient.SetAttribute(
            "PacketSize", UintegerValue(videoPacketSize));

        videoClient.SetAttribute(
            "Interval", TimeValue(videoInterval));

        videoClient.SetAttribute(
            "Remote",
            AddressValue(addressUtils::ConvertToSocketAddress(
                ueAddress, videoPort)));

        clientApps.Add(videoClient.Install(remoteHost));

        // Uplink control client on the UAV
        UdpClientHelper controlClient;

        controlClient.SetAttribute(
            "MaxPackets", UintegerValue(0xFFFFFFFF));

        controlClient.SetAttribute(
            "PacketSize", UintegerValue(controlPacketSize));

        controlClient.SetAttribute(
            "Interval", TimeValue(controlInterval));

        controlClient.SetAttribute(
            "Remote",
            AddressValue(addressUtils::ConvertToSocketAddress(
                remoteHostIpv4Address, controlPort)));

        clientApps.Add(controlClient.Install(ue));
        // Uplink background traffic client on the UAV
UdpClientHelper backgroundClient;

backgroundClient.SetAttribute(
    "MaxPackets", UintegerValue(0xFFFFFFFF));

backgroundClient.SetAttribute(
    "PacketSize", UintegerValue(backgroundPacketSize));

backgroundClient.SetAttribute(
    "Interval", TimeValue(backgroundInterval));

backgroundClient.SetAttribute(
    "Remote",
    AddressValue(addressUtils::ConvertToSocketAddress(
        remoteHostIpv4Address, backgroundPort)));

clientApps.Add(backgroundClient.Install(ue));

        // Activate separate QoS flows on this UE
        nrHelper->ActivateDedicatedQosFlow(
            ueDevice, videoQos, videoRule);

        nrHelper->ActivateDedicatedQosFlow(
            ueDevice, controlQos, controlRule);
        nrHelper->ActivateDedicatedQosFlow(
    ueDevice, backgroundQos, backgroundRule);  
    }
};

// First group: UAV 0 and UAV 2
installUavTraffic(
    ue1flowContainer, ue1flowNetDev, ue1FlowIpIface);

// Second group: UAV 1 and UAV 3
installUavTraffic(
    ue2flowsContainer, ue2flowsNetDev, ue2FlowsIpIface);


    // start UDP server and client apps
    serverApps.Start(udpAppStartTime);
    clientApps.Start(udpAppStartTime);
    serverApps.Stop(simTime);
    clientApps.Stop(simTime);

    // enable the traces provided by the nr module
    if (enableNrHelperTraces)
    {
        nrHelper->EnableTraces();
    }

    FlowMonitorHelper flowmonHelper;
    NodeContainer endpointNodes;
    endpointNodes.Add(remoteHost);
    endpointNodes.Add(gridScenario.GetUserTerminals());

    Ptr<ns3::FlowMonitor> monitor = flowmonHelper.Install(endpointNodes);
    monitor->SetAttribute("DelayBinWidth", DoubleValue(0.001));
    monitor->SetAttribute("JitterBinWidth", DoubleValue(0.001));
    monitor->SetAttribute("PacketSizeBinWidth", DoubleValue(20));

    Simulator::Stop(simTime);
    Simulator::Run();

    double averageFlowThroughput = 0.0;
    double averageFlowDelay = 0.0;

    std::ofstream delayFile;
    std::ofstream throughputFile;

    std::ostringstream delayFileName;
    std::ostringstream throughputFileName;

    std::string lcSced;
    lcSced = enableQoSLcScheduler ? "LcQos" : "LcRR";

    if (simTag.empty())
    {
        delayFileName << "Delay"
                      << "_" << schedulerType.c_str() << "_" << lcSced.c_str() << ".txt";

        throughputFileName << "Throughput"
                           << "_" << schedulerType.c_str() << "_" << lcSced.c_str() << ".txt";
    }
    else
    {
        delayFileName << outputDir << "Delay" << simTag << std::string(".txt").c_str();
        throughputFileName << outputDir << "Throughput" << simTag << std::string(".txt").c_str();
    }

    if (enableQosTrafficTraces)
    {
        delayFile.open(delayFileName.str());
        delayFile.setf(std::ios_base::fixed);

        if (!delayFile.is_open())
        {
            NS_ABORT_MSG("Can't open file " << delayFileName.str());
        }
        delayFile << "source_address"
                  << "\t"
                  << "source_port"
                  << "\t"
                  << "dest_address"
                  << "\t"
                  << "dest_port"
                  << "\t"
                  << "delay"
                  << "\n";

        throughputFile.open(throughputFileName.str());
        throughputFile.setf(std::ios_base::fixed);

        if (!throughputFile.is_open())
        {
            NS_ABORT_MSG("Can't open file " << throughputFileName.str());
        }

        throughputFile << "source_port"
                       << "\t"
                       << "dest_port"
                       << "\t"
                       << "Throughput"
                       << "\t"
                       << "Delay"
                       << "\n";
    }

    /*
     * To check what was installed in the memory, i.e., BWPs of gNB Device, and its configuration.
     * Example is: Node 1 -> Device 0 -> BandwidthPartMap -> {0,1} BWPs -> NrGnbPhy -> Numerology,
    GtkConfigStore config;
    config.ConfigureAttributes ();
    */

    // Print per-flow statistics
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowmonHelper.GetClassifier());
    FlowMonitor::FlowStatsContainer stats = monitor->GetFlowStats();

    std::ofstream outFile;
    std::string filename = outputDir + "/" + simTag;
    outFile.open(filename.c_str(), std::ofstream::out | std::ofstream::trunc);
    if (!outFile.is_open())
    {
        std::cerr << "Can't open file " << filename << std::endl;
        return 1;
    }

    outFile.setf(std::ios_base::fixed);

    double flowDuration = (simTime - udpAppStartTime).GetSeconds();
    for (auto i = stats.begin(); i != stats.end(); ++i)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(i->first);

        if (enableQosTrafficTraces)
        {
            for (uint32_t j = 0; j < i->second.delayHistogram.GetNBins(); j++)
            {
                Histogram h = i->second.delayHistogram;
                if (h.GetBinCount(j))
                {
                    for (uint32_t k = 0; k < h.GetBinCount(j); k++)
                    {
                        delayFile << t.sourceAddress << "\t" << t.sourcePort << "\t"
                                  << t.destinationAddress << "\t" << t.destinationPort << "\t"
                                  << h.GetBinStart(j) << "\n";
                    }
                }
            }
        }

        std::stringstream protoStream;
        protoStream << (uint16_t)t.protocol;
        if (t.protocol == 6)
        {
            protoStream.str("TCP");
        }
        if (t.protocol == 17)
        {
            protoStream.str("UDP");
        }
        outFile << "Flow " << i->first << " (" << t.sourceAddress << ":" << t.sourcePort << " -> "
                << t.destinationAddress << ":" << t.destinationPort << ") proto "
                << protoStream.str() << "\n";
        outFile << "  Tx Packets: " << i->second.txPackets << "\n";
        outFile << "  Tx Bytes:   " << i->second.txBytes << "\n";
        outFile << "  TxOffered:  " << i->second.txBytes * 8.0 / flowDuration / 1000.0 / 1000.0
                << " Mbps\n";
        outFile << "  Rx Bytes:   " << i->second.rxBytes << "\n";
        if (i->second.rxPackets > 0)
        {
            // Measure the duration of the flow from receiver's perspective
            averageFlowThroughput += i->second.rxBytes * 8.0 / flowDuration / 1000 / 1000;
            averageFlowDelay += 1000 * i->second.delaySum.GetSeconds() / i->second.rxPackets;

            double throughput = i->second.rxBytes * 8.0 / flowDuration / 1000 / 1000;
            double delay = 1000 * i->second.delaySum.GetSeconds() / i->second.rxPackets;

            outFile << "  Throughput: " << i->second.rxBytes * 8.0 / flowDuration / 1000 / 1000
                    << " Mbps\n";
            outFile << "  Mean delay:  "
                    << 1000 * i->second.delaySum.GetSeconds() / i->second.rxPackets << " ms\n";
            // outFile << "  Mean upt:  " << i->second.uptSum / i->second.rxPackets / 1000/1000 << "
            // Mbps \n";
            outFile << "  Mean jitter:  "
                    << 1000 * i->second.jitterSum.GetSeconds() / i->second.rxPackets << " ms\n";

            if (enableQosTrafficTraces)
            {
                throughputFile << t.sourcePort << "\t" << t.destinationPort << "\t" << throughput
                               << "\t" << delay << std::endl;
            }
        }
        else
        {
            outFile << "  Throughput:  0 Mbps\n";
            outFile << "  Mean delay:  0 ms\n";
            outFile << "  Mean jitter: 0 ms\n";

            if (enableQosTrafficTraces)
            {
                throughputFile << t.sourcePort << "\t" << t.destinationPort << "\t" << 0 << "\t"
                               << 0 << std::endl;
            }
        }
        outFile << "  Rx Packets: " << i->second.rxPackets << "\n";

        // Initial deadline analysis using FlowMonitor delay histogram.
        double deadlineSeconds = 0.0;

        if (t.destinationPort == 6000)
        {
            deadlineSeconds = 0.020; // Control: 20 ms
        }
        else if (t.destinationPort == 5000)
        {
            deadlineSeconds = 0.100; // Video: 100 ms
        }

        if (deadlineSeconds > 0.0)
        {
            uint64_t onTimePackets = 0;

            Histogram h = i->second.delayHistogram;

            for (uint32_t j = 0; j < h.GetNBins(); ++j)
            {
                double binStart = h.GetBinStart(j);

                // Count bins completely inside the deadline.
                if (binStart + 0.001 <= deadlineSeconds)
                {
                    onTimePackets += h.GetBinCount(j);
                }
            }

            uint64_t deadlineMisses =
                i->second.rxPackets - onTimePackets;

            double deadlineSuccessRatio = 0.0;

            if (i->second.rxPackets > 0)
            {
                deadlineSuccessRatio =
                    100.0 * onTimePackets / i->second.rxPackets;
            }

            outFile << "  Deadline: "
                    << deadlineSeconds * 1000.0 << " ms\n";

            outFile << "  On-time packets: "
                    << onTimePackets << "\n";

            outFile << "  Deadline misses (estimated): "
                    << deadlineMisses << "\n";

            outFile << "  Deadline success ratio (estimated): "
                    << deadlineSuccessRatio << " %\n";
        }

    }

    outFile << "\n\n  Mean flow throughput: " << averageFlowThroughput / stats.size() << "\n";
    outFile << "  Mean flow delay: " << averageFlowDelay / stats.size() << "\n";

    outFile.close();

    std::ifstream f(filename.c_str());

    if (f.is_open())
    {
        std::cout << f.rdbuf();
    }

    Simulator::Destroy();
    return 0;
}
