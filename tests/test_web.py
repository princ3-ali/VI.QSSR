"""The settings page's server over a real connection to this PC, with a simulated game behind it.
Run after build.py. --serve STATE keeps it open to look at the page."""
import http.client
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path
from tempfile import TemporaryDirectory

root=Path(__file__).resolve().parents[1]
ver=next((a for a in sys.argv[1:] if a.startswith('01.')),'01.003.001')
PORT=8112

def ask(method,path,headers=None,host='127.0.0.1:8112'):
    c=http.client.HTTPConnection('127.0.0.1',PORT,timeout=10)
    c.putrequest(method,path,skip_host=True)
    if host is not None: c.putheader('Host',host)
    for k,v in (headers or {}).items(): c.putheader(k,v)
    c.endheaders()
    r=c.getresponse(); body=r.read(); c.close()
    return r.status,body,r
def change(name,value): return ask('POST',f'/set?name={name}&value={value}',{'X-QSSR':'1'})
def state(): return json.loads(ask('GET','/state')[1])

with TemporaryDirectory() as d:
    exe=Path(d)/'serve'
    subprocess.run([os.environ.get('QSSR_HOST_CLANG','clang'),'-std=c11','-D_GNU_SOURCE','-Wall','-Wextra','-Werror','-Wno-unused-function',
                    f'-DQS_SETTINGS_PATH="{d}/settings.txt"','-Isrc','-Isrc/obj',f'-Isrc/obj/{ver}',f'-Isrc/game/{ver}',
                    'tests/test_page.c','src/web.c','-o',exe],cwd=root,check=True)
    def start(game):
        p=subprocess.Popen([exe,game],stdout=open(Path(d)/game,'w'))
        for _ in range(100):
            try: ask('GET','/'); return p
            except OSError: time.sleep(.05)
        raise AssertionError('no server')
    if '--serve' in sys.argv:
        start(sys.argv[sys.argv.index('--serve')+1]).wait()
    p=start('menu')
    try:
        status,body,r=ask('GET','/')
        assert status==200 and body==(root/'src/settings_page.html').read_bytes() and r.getheader('X-Frame-Options')=='DENY'
        assert not r.getheader('Access-Control-Allow-Origin') and b'log' not in body.lower() and b'test' not in body.lower()
        first={'game':1,'menu':1,'qssr':1,'input':960,'output':1440,'sharpness':70,'textures':1,'running':1440,
               'inputs':[1440,1112,1080,1008,960,900,846,720,480],'outputs':[1440,1800,2160]}
        assert state()==first
        # from another website, or by a name: nothing changes
        assert ask('POST','/set?name=qssr&value=0')[0]==403
        for host in ('evil.example','evil.example:8112',None,'','1.2.3.4.evil.example','localhost'): assert ask('GET','/state',host=host)[0]==403
        assert ask('POST','/set?name=qssr&value=0',{'X-QSSR':'1'},host='evil.example')[0]==403
        assert ask('OPTIONS','/set',{'Origin':'http://evil.example'})[0]==405
        # no files, no other commands, no values the menu does not have
        for path in ('/set?name=qssr&value=0','/payload.log','/test-log.csv','/settings.txt','/../settings.txt','/state/'): assert ask('GET',path,{'X-QSSR':'1'})[0]==404
        for name,value in (('qssr',2),('qssr',-1),('input',1000),('input',0),('output',1080),('sharpness',101),('sharpness',-1),('sharpness','7x'),('sharpness','1e1'),
                           ('textures',2),('run',1),('page',0),('SettingsPage',0),('own',1),('exposure',1),('light',1),('normal',1),('sharpness',4294967296)):
            assert change(name,value)[0]==409,(name,value)
        assert ask('POST','/set',{'X-QSSR':'1'})[0]==400 and change('x'*200,1)[0]==400 and change('sharpness','')[0] in (400,409)
        time.sleep(.2); assert state()==first and not (Path(d)/'settings.txt').exists()
        # each setting, as the menu would do it
        for name,value in (('qssr',0),('qssr',1),('input',1440),('input',1008),('output',2160),('sharpness',0),('sharpness',100),('textures',0)):
            assert change(name,value)[:2]==(200,b'ok'); time.sleep(.15); assert state()[name]==value
        s=state(); assert s['running']==1440 and s['output']==2160
        time.sleep(.6)
        assert (Path(d)/'settings.txt').read_text()=='QSSR=On\nInput=1008p\nOutput=2160p\nSharpness=100\nSharpTextures=Off\nSettingsPage=On\n'
        said=(Path(d)/'menu').read_text()
        assert 'Settings page: open on port 8112' in said and 'input 1440\ninput 1008' in said and '127.0.0.1' not in said
        # half requests, nonsense, people who leave, too many at once
        idle=[socket.create_connection(('127.0.0.1',PORT)) for _ in range(6)]
        idle[0].sendall(b'GET / HT'); time.sleep(.2)
        for c in idle: c.close()
        time.sleep(.3)
        for junk in (b'\r\n\r\n',b'GET\r\n\r\n',b'\0'*3000,b'A'*5000,b'GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nX: '+b'y'*4000):
            c=socket.create_connection(('127.0.0.1',PORT)); c.settimeout(5)
            try: c.sendall(junk); c.recv(200)
            except OSError: pass
            c.close()
        time.sleep(.3)
        c=socket.create_connection(('127.0.0.1',PORT))
        for b in b'GET /state HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n': c.sendall(bytes([b])); time.sleep(.002)
        assert c.recv(100).startswith(b'HTTP/1.1 200'); c.close()
        assert p.poll() is None
    finally: p.kill(); p.wait()
    for game,menu in (('off',None),('loading',0),('nomenu',-1),('busy',1)):
        p=start(game)
        try:
            s=state(); assert s=={'game':0} if game=='off' else s['menu']==menu
            assert ask('GET','/')[0]==200
            status,body,_=change('sharpness',30)
            assert status==(200 if game=='busy' else 409)
            if game=='busy':            # the game says no: the old value is shown again
                assert change('input',720)[0]==200; time.sleep(.2); assert state()['input']==960
        finally: p.kill(); p.wait()
    # nobody turned it on: nothing listens
    p=subprocess.Popen([exe,'never'],stdout=open(Path(d)/'never','w'))
    try:
        time.sleep(1)
        try: ask('GET','/'); raise AssertionError('open without being asked')
        except OSError: pass
        assert p.poll() is None and not (Path(d)/'never').read_text()
    finally: p.kill(); p.wait()
    # turned off: the port is closed, also for someone who is connected. Then on again.
    p=start('toggle')
    try:
        c=socket.create_connection(('127.0.0.1',PORT)); c.settimeout(5); time.sleep(2)
        try: assert c.recv(10)==b''
        except ConnectionResetError: pass
        try: ask('GET','/'); raise AssertionError('still open')
        except OSError: pass
        time.sleep(2.6); assert state()['menu']==1
        said=(Path(d)/'toggle').read_text(); assert said.count('Settings page: open')==2 and said.count('Settings page: off')==1
    finally: p.kill(); p.wait()
print('Settings page: only the five settings, only from the page itself, passed')
