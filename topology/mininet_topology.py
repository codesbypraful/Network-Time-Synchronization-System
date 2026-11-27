#!/usr/bin/env python3
"""Mininet topology: C UDP server h1, C UDP clients h2/h3, OVS switch s1."""
from mininet.topo import Topo
from mininet.net import Mininet
from mininet.node import RemoteController, OVSSwitch
from mininet.cli import CLI
from mininet.log import setLogLevel, info

class TimeSyncTopo(Topo):
    def build(self):
        s1 = self.addSwitch('s1', protocols='OpenFlow13')
        h1 = self.addHost('h1', ip='10.0.0.1/24')
        h2 = self.addHost('h2', ip='10.0.0.2/24')
        h3 = self.addHost('h3', ip='10.0.0.3/24')
        self.addLink(h1, s1, bw=10, delay='5ms')
        self.addLink(h2, s1, bw=10, delay='5ms')
        self.addLink(h3, s1, bw=10, delay='5ms')

def run():
    net = Mininet(topo=TimeSyncTopo(), controller=None, switch=OVSSwitch,
                  autoSetMacs=True, waitConnected=True, build=False)
    net.addController('c0', controller=RemoteController, ip='127.0.0.1', port=6653)
    net.build(); net.start()
    info('\n*** h1=server 10.0.0.1, h2/h3=clients; all hosts use the C binaries.\n')
    info('*** From Mininet CLI: h1 /ABS/PATH/server --host 10.0.0.1 --port 5005 &\n')
    info('*** Then run clients from h2/h3. See README for exact commands.\n')
    CLI(net)
    net.stop()

if __name__ == '__main__':
    setLogLevel('info')
    run()
