"""Optional PC Ethernet. Never run a guest in the launcher's network namespace."""
import ipaddress
import json
import os
from pathlib import Path
import subprocess
import sys

LOCAL=('192.0.2.2','192.0.2.1','192.0.2.3')
ONLINE=('10.0.2.15','10.0.2.2','10.0.2.3')
MAC='02:6d:73:68:00:01'

def lease(mode):
    if mode=='local': return LOCAL
    if mode=='internet': return ONLINE
    raise ValueError('invalid Ethernet mode')

def record(mode):
    # Droidmony's net.cc expects the in-memory little-endian IPv4 values.
    ip,router,dns=(int.from_bytes(ipaddress.IPv4Address(s).packed,'little') for s in lease(mode))
    return f'{ip} 24 {router} {dns} 1\n'

def stage_lan(root,board,session,mode):
    ip,router,dns=lease(mode)
    def put(path,text):
        target=board/path
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text(text)

    for idx,name in enumerate(('lo','eth0','wlan0','rmnet0'),1):
        wired=name=='eth0'
        loop=name=='lo'
        values={'address':'00:00:00:00:00:00' if loop else f'02:6d:73:68:00:{idx-1:02x}',
                'mtu':65536 if loop else 1500,'ifindex':idx,'speed':1000,'duplex':'full',
                'carrier':int(wired or loop),'operstate':'unknown' if loop else 'up' if wired else 'down',
                'type':772 if loop else 1,'flags':'0x9' if loop else '0x1003' if wired else '0x1002'}
        for key,value in values.items():
            put(f'sys/class/net/{name}/{key}',f'{value}\n')
        for direction in ('rx','tx'):
            for key in ('bytes','packets','errors','dropped'):
                put(f'sys/class/net/{name}/statistics/{direction}_{key}','0\n')
    config='system/etc/communication/netmanager_ext/ethernet_interfaces.json'
    if (root/config).is_file():
        settings={'iface':'eth0','caps':[11,12,15],'ip':ip,'gateway':router,'dns':dns,
                  'netmask':'255.255.255.0','route':'0.0.0.0','routemask':'0.0.0.0'}
        put(config,json.dumps({'config_ethernet_interfaces':[settings]},separators=(',',':'))+'\n')
    put('dev/msh/net',record(mode))
    (session/'net').write_text(record(mode))

def wrap(cmd,mode):
    """First create a dedicated network namespace. Only then start bwrap."""
    if mode=='none': return cmd
    ip,router,dns=lease(mode)
    if mode=='local':
        wrapper=['unshare','--map-root-user','--net','--']
    else:
        if not Path('/dev/net/tun').is_char_device():
            raise RuntimeError('pasta requires /dev/net/tun. No fallback to the host network.')
        wrapper=['pasta','--foreground','--quiet','-4','--config-net','--ns-ifname','eth0',
                 '--ns-mac-addr',MAC,'--address',ip+'/24','--gateway',router,'--mtu','1500',
                 '--no-map-gw','--dns-forward',dns,'--no-dhcp','--no-icmp',
                 '-t','none','-u','none','-T','none','-U','none','--']
    guest=cmd.copy()
    guest.insert(guest.index('--unshare-all')+1,'--share-net')
    return wrapper+[sys.executable,'-I','-B',str(Path(__file__).resolve()),mode,
                    str(os.stat('/proc/self/ns/net').st_ino),*guest]

def prepare(mode,parent,cmd):
    if os.stat('/proc/self/ns/net').st_ino==int(parent):
        sys.exit('Refusing to use the launcher network namespace')
    if not cmd or cmd[0]!='bwrap':
        sys.exit('Expected the sandbox launcher')
    ip,router,dns=lease(mode)
    def net(*args):
        subprocess.run(['ip',*args],check=True)
    if mode=='local':
        # No host interface, DNS server or Internet route. A guest may bind
        # its own address and talk to local programs in this sandbox only.
        net('link','set','lo','up')
        net('address','add',ip+'/32','dev','lo')
        links=json.loads(subprocess.check_output(['ip','-j','link','show']))
        if [d['ifname'] for d in links]!=['lo']:
            sys.exit('Unexpected interface in local network namespace')
    else:
        addresses=json.loads(subprocess.check_output(['ip','-j','-4','addr','show','dev','eth0']))
        if not any(a['local']==ip and a['prefixlen']==24 for d in addresses for a in d['addr_info']):
            sys.exit('Missing isolated Ethernet address')
    print(f'Ethernet: {mode} in a private namespace',file=sys.stderr,flush=True)
    os.execvp(cmd[0],cmd)

if __name__=='__main__':
    prepare(sys.argv[1],sys.argv[2],sys.argv[3:])
