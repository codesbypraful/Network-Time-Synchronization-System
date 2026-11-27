"""Ryu SDN controller: learning switch plus explicit high-priority classification
for UDP time-sync traffic (destination UDP port 5005).
Run with: ryu-manager sdn/time_sync_controller.py
"""
from ryu.base import app_manager
from ryu.controller import ofp_event
from ryu.controller.handler import CONFIG_DISPATCHER, MAIN_DISPATCHER, set_ev_cls
from ryu.ofproto import ofproto_v1_3
from ryu.lib.packet import packet, ethernet, ipv4, udp
from ryu.lib.packet import ether_types

class TimeSyncController(app_manager.RyuApp):
    OFP_VERSIONS = [ofproto_v1_3.OFP_VERSION]
    SYNC_PORT = 5005
    def __init__(self, *args, **kwargs):
        super(TimeSyncController, self).__init__(*args, **kwargs)
        self.mac_to_port = {}

    @set_ev_cls(ofp_event.EventOFPSwitchFeatures, CONFIG_DISPATCHER)
    def switch_features(self, ev):
        dp=ev.msg.datapath; ofp=dp.ofproto; parser=dp.ofproto_parser
        # Table-miss: send unknown packets to controller for learning.
        match=parser.OFPMatch()
        actions=[parser.OFPActionOutput(ofp.OFPP_CONTROLLER, ofp.OFPCML_NO_BUFFER)]
        dp.send_msg(parser.OFPFlowMod(datapath=dp, priority=0, match=match,
                                     instructions=[parser.OFPInstructionActions(ofp.OFPIT_APPLY_ACTIONS, actions)]))
        self.logger.info('Switch %s connected; table-miss installed', dp.id)

    def add_flow(self, dp, priority, match, actions, idle_timeout=60):
        parser=dp.ofproto_parser; ofp=dp.ofproto
        inst=[parser.OFPInstructionActions(ofp.OFPIT_APPLY_ACTIONS, actions)]
        dp.send_msg(parser.OFPFlowMod(datapath=dp, priority=priority, match=match,
                                     instructions=inst, idle_timeout=idle_timeout))

    @set_ev_cls(ofp_event.EventOFPPacketIn, MAIN_DISPATCHER)
    def packet_in(self, ev):
        msg=ev.msg; dp=msg.datapath; ofp=dp.ofproto; parser=dp.ofproto_parser
        in_port=msg.match['in_port']; pkt=packet.Packet(msg.data)
        eth=pkt.get_protocol(ethernet.ethernet)
        if eth is None or eth.ethertype == ether_types.ETH_TYPE_LLDP: return
        dst, src=eth.dst, eth.src; dpid=dp.id
        self.mac_to_port.setdefault(dpid,{})[src]=in_port
        out_port=self.mac_to_port[dpid].get(dst, ofp.OFPP_FLOOD)
        actions=[]
        ip=pkt.get_protocol(ipv4.ipv4); udp_pkt=pkt.get_protocol(udp.udp)
        is_sync=bool(ip and udp_pkt and udp_pkt.dst_port == self.SYNC_PORT)
        if is_sync:
            # Higher OpenFlow rule priority explicitly classifies synchronization packets.
            # Queue scheduling requires OVS QoS queues; see README for optional extension.
            self.logger.info('SYNC traffic classified: %s:%s -> %s:%s on switch %s',
                             ip.src, udp_pkt.src_port, ip.dst, udp_pkt.dst_port, dpid)
        actions.append(parser.OFPActionOutput(out_port))
        if out_port != ofp.OFPP_FLOOD:
            if is_sync:
                match=parser.OFPMatch(in_port=in_port, eth_src=src, eth_dst=dst,
                                      eth_type=ether_types.ETH_TYPE_IP, ip_proto=17,
                                      udp_dst=self.SYNC_PORT)
                self.add_flow(dp, 300, match, actions)
            else:
                match=parser.OFPMatch(in_port=in_port, eth_src=src, eth_dst=dst)
                self.add_flow(dp, 10, match, actions)
        data=None if msg.buffer_id != ofp.OFP_NO_BUFFER else msg.data
        dp.send_msg(parser.OFPPacketOut(datapath=dp, buffer_id=msg.buffer_id,
                    in_port=in_port, actions=actions, data=data))
