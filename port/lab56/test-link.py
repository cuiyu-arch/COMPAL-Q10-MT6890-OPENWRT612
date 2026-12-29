"""Run the shipped watcher against simulated netifd, modem, sysfs and time."""
from pathlib import Path
import tempfile,subprocess
src=Path(__file__).resolve().parent
root=Path((src.parents[1]/'out/lab56/last').read_text().strip())/'root'
watch=(root/'usr/libexec/q10-cell-watch').read_text()
assert watch==(src/'q10-cell-watch').read_text()
assert 'q10-cell-watch' in (root/'etc/init.d/q10-services').read_text()
assert watch.endswith('\nrun\n')
watch=watch[:-4].replace('/var/lock/','./').replace('/usr/sbin/q10-data','data').replace('/usr/sbin/q10-diag','diag').replace('/tmp/q10-update/lock','./updating')
stubs=r"""
net=./net;state=./data;dir=./log;boot=./md
mkdir -p net/ccmni2 net/ccmni3 data log
echo 'md1:4 ready' >md
enabled=1
reg=MIPC_NW_REGISTER_STATE_HOME
call='{"result":0,"count":0}'
live=ccmni2;cached=ccmni2;up=true;auto=true;pending=false;changes=
uci(){ if [ "$2" = changes ];then echo "$changes";else echo q10cell;fi; }
data(){ test "$enabled" = 1; }
diag(){ echo "$1" >>logging; }
sleep(){ :; }
logger(){ :; }
timeout(){ case "$5" in --get_call_status) echo "$call";; --check_nw_status) echo "$reg";; *)return 1;;esac; }
ubus(){ case "$5" in status) echo ok;;down|up) echo "$5" >>actions;; *)return 1;;esac; }
jsonfilter(){
 case "$4" in
 @.up) echo "$up";; @.autostart) echo "$auto";; @.pending) echo "$pending";;
 @.l3_device) echo "$live";; @.ifname) echo "$cached";; *)return 1;;esac
}
event(){ now=$1; obs=$(observe); tick; :; }
need(){ [ "$1" = "$2" ] || { echo "time $now: expected $2 got $1";exit 9; }; }
touch actions
echo 0x1003 >net/ccmni2/flags;echo 1 >net/ccmni2/carrier
event 37465;need "$obs" up:ccmni2
# Link loss for 5 seconds, then a persistent close with IMS still present.
echo 0 >net/ccmni2/carrier;event 37470
echo 1 >net/ccmni2/carrier;event 37475
need "$(cat actions)" ""
echo 0x1002 >net/ccmni2/flags
reg=SEARCHING;event 37497;event 37522;event 37530;event 37540
need "$(cat actions)" ""
reg=MIPC_NW_REGISTER_STATE_ROAMING;event 37545;event 37550
need "$(cat actions)" "$(printf 'down\nup')"
need "$(cat logging)" cell
event 37560;event 37600
need "$tries" 1
# Data came back on the other channel. Neither counter nor link tied to ccmni2.
live=ccmni3;cached=ccmni3;echo 0x1003 >net/ccmni3/flags;echo 1 >net/ccmni3/carrier
event 37630;event 37755;need "$tries" 0
echo 0 >net/ccmni3/carrier
event 37760;enabled=0;event 37785;event 37790
enabled=1;changes=user;event 37800;event 37805;changes=
call='{"result":0,"count":1}';event 37810;event 37815
call=unknown;event 37820;event 37825
call=result:0,count:0;pending=true;event 37830;event 37865
pending=false;auto=false;event 37870;event 37905
auto=true;live=ccmni1;cached=ccmni1;event 37910;event 37950
live=ccmni3;event 37955;event 38000
cached=ccmni3;echo 'md1:5 fault' >md;event 38001;event 38031;event 38041
need "$(wc -l <actions)" 2
echo 'md1:4 ready' >md
event 38050;echo 1 >net/ccmni3/carrier;event 38055
need "$(wc -l <actions)" 2
up=false;event 38060;event 38085;event 38090
need "$(cat actions)" "$(printf 'down\nup\nup')"
need "$tries" 1
echo 1 >net/ccmni3/carrier;up=true;event 38100;event 38230
touch data/md-exception data/md-recovering
echo 0 >net/ccmni3/carrier;event 38240;event 38248;event 38250
need "$(wc -l <actions)" 3
rm data/md-recovering
event 38252;event 38253;need "$(wc -l <actions)" 3
event 38254;need "$(wc -l <actions)" 5
echo 1 >net/ccmni3/carrier;event 38255;event 38400
echo 0 >net/ccmni3/carrier;event 38402;event 38408;event 38410
need "$(wc -l <actions)" 5
event 38412;need "$(wc -l <actions)" 7
echo "PASS Lab56 5s loss, sustained loss, roaming, call, pending, disabled, IMS, stale session, ccmni3, backoff"
"""
with tempfile.TemporaryDirectory() as d:
 subprocess.run(['sh','-u'],input=watch+stubs,text=True,cwd=d,check=True)
