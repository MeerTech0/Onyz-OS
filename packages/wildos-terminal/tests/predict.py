"""predict.py PREDICT_SO COMMANDS INTEGRATION_SH SCRATCH_DIR
Types into bash on an emulated screen and checks what predict.c shows.
Needs pyte. Run it against each new Debian bash before allowing that version
in bash-integration.sh."""
import pty,os,time,select,sys,fcntl,termios,struct,signal,pyte,shutil
from concurrent.futures import ThreadPoolExecutor
SO,LIST,HOOK,H=sys.argv[1:5]
os.makedirs(H,exist_ok=True)
shutil.copy("/etc/skel/.bashrc",H+"/.bashrc")
long="echo "+"abcdefghi "*14+"END"
open(H+"/.bash_history","w").write("ls -la\ngit status\ndocker compose up -d\necho caf\u00e9 \u65e5\u672c\u8a9e done\n"+long+"\n")
for d in("zedone","zedtwo"):os.makedirs(H+"/w/"+d,exist_ok=True)
open(H+"/plain","w").write(f". {HOOK}\n")
open(H+"/pred","w").write(f"export WILDOS_TERMINAL_PREDICT='38;2;10;20;30' WILDOS_TERMINAL_PREDICT_SO={SO} WILDOS_TERMINAL_PREDICT_LIST={LIST}\n. {HOOK}\n")
class T:
    def __init__(s,rc="pred",cols=80,lang="C.UTF-8"):
        s.scr=pyte.Screen(cols,24);s.st=pyte.ByteStream(s.scr);s.edit=H+f"/edit{time.monotonic_ns()}"
        open(s.edit,"w").close()
        env=dict(os.environ,HOME=H,TERM="xterm-256color",LANG=lang,LC_ALL=lang,HISTFILE=H+"/.bash_history",WILDOS_TERMINAL_EDIT_FILE=s.edit)
        t=time.time();s.pid,s.fd=pty.fork()
        if s.pid==0:
            os.chdir(H+"/w");os.execvpe("bash",["bash","--rcfile",H+"/"+rc,"-i"],env)
        fcntl.ioctl(s.fd,termios.TIOCSWINSZ,struct.pack("HHHH",24,cols,0,0))
        s.send(b"unset HISTFILE; PS1='$ '; echo RE''ADY\r",0)
        while "READY" not in "".join(x.rstrip()+"|" for x in s.scr.display if x.startswith("READY")):
            s.rd(.01)
            if time.time()-t>10:print("no start",s.lines());break
        s.ms=(time.time()-t)*1000
        s.rd(.3)
    def rd(s,t):
        e=time.time()+t
        while time.time()<e:
            if select.select([s.fd],[],[],.01)[0]:
                try:s.st.feed(os.read(s.fd,65536))
                except OSError:return
    def send(s,b,t=.35):os.write(s.fd,b if isinstance(b,bytes) else b.encode());s.rd(t);return s
    def lines(s):return [x.rstrip() for x in s.scr.display if x.strip()]
    def ghost(s):
        r=s.scr.buffer[s.scr.cursor.y];return "".join(r[i].data for i in range(s.scr.cursor.x,s.scr.columns) if r[i].fg=="0a141e").rstrip()
    def rss(s):return int([l for l in open(f"/proc/{s.pid}/status") if "VmRSS" in l][0].split()[1])
    def close(s):
        try:os.kill(s.pid,signal.SIGKILL)
        except ProcessLookupError:pass
        os.close(s.fd);os.waitpid(s.pid,0)
tests=[]
def test(f):tests.append(f);return f
@test
def history_ghost(t):t.send("docker c");return t.ghost()=="ompose up -d" and t.scr.cursor.x==10,t.ghost()
@test
def history_tab(t):t.send("docker c").send("\t");return t.lines()[-1]=="$ docker compose up -d" and not t.ghost(),t.lines()[-1]
@test
def history_right(t):t.send("docker c").send("\x1b[C");return t.lines()[-1]=="$ docker compose up -d",t.lines()[-1]
@test
def common_tab(t):t.send("sudo ap").send("\t");return t.lines()[-1]=="$ sudo apt update",t.lines()[-1]
@test
def latest_wins(t):t.send("echo first one\r").send("echo first two\r").send("echo fi");return t.ghost()=="rst two",t.ghost()
@test
def enter_clears(t):t.send("echo first one\r").send("echo f\r");l=t.lines();return l[-3:]==["$ echo f","f","$"],l[-3:]
@test
def ctrl_c_clears(t):t.send("docker c").send("\x03");l=t.lines();return l[-2:]==["$ docker c^C","$"],l[-2:]
@test
def double_tab_lists(t):t.send("cd zed").send("\t").send("\t",.6);l=t.lines();return any("zedone" in x and "zedtwo" in x for x in l) and l[-1]=="$ cd zed",l[-3:]
@test
def normal_tab(t):t.send("cd zedo").send("\t",.6);return t.lines()[-1]=="$ cd zedone/",t.lines()[-1]
@test
def ctrl_r(t):t.send("\x12").send("compose");l=t.lines()[-1];ok="reverse-i-search" in l and not t.ghost();t.send("\x1b[C");return ok and t.lines()[-1]=="$ docker compose up -d",(l,t.lines()[-1])
@test
def up_arrow(t):t.send("\x1b[A").send("\x1b[A");return "RE''ADY" not in t.lines()[-1] or not t.ghost(),t.lines()[-2:]
@test
def middle_no_ghost(t):t.send("docker c").send("\x1b[D");return t.ghost()=="" and t.lines()[-1]=="$ docker c",t.lines()[-1]
@test
def backspace(t):t.send("docker cx").send("\x7f");return t.ghost()=="ompose up -d",t.ghost()
@test
def long_wrap(t):
    t.send("echo ab");g=t.ghost();one=t.scr.cursor.y;t.send("\t");a="".join(x for x in t.scr.display[one:one+3]).rstrip();return len(g)==70 and a=="$ "+long,(len(g),a[-20:])
@test
def wide_chars(t):t.send("echo ca").send("\t").send("\r");return t.lines()[-2].replace(" ","")=="caf\u00e9\u65e5\u672c\u8a9edone",t.lines()[-2:]
@test
def read_e_none(t):t.send("read -e x\r").send("docker c");return t.ghost()=="",t.ghost()
@test
def read_s_none(t):t.send("read -s x\r").send("docker c");return "docker c" not in t.lines()[-1],t.lines()[-1]
@test
def select_delete(t):
    t.send("echo hello world");open(t.edit,"w").write("delete\n-5\nworld");t.send("\x1b[59999~");return t.lines()[-1]=="$ echo hello",t.lines()[-1]
@test
def paste(t):t.send("\x1b[200~docker c\x1b[201~");t.send("\t");return t.lines()[-1]=="$ docker compose up -d",t.lines()[-1]
@test
def colour_prompt(t):
    t.send("PS1='\\[\\e]0;hi\\a\\]\\[\\e[01;32m\\]me@pc\\[\\e[0m\\]:~$ '\r").send("echo ab");g=t.ghost();n=t.scr.cursor.x;t.send("\t");return n==16 and len(g)==63 and "END" in "".join(t.lines()) and "<" not in "".join(t.lines()),(n,len(g),t.lines()[-3:])
@test
def narrow_resize(t):
    fcntl.ioctl(t.fd,termios.TIOCSWINSZ,struct.pack("HHHH",24,40,0,0));t.scr.resize(24,40);os.kill(t.pid,signal.SIGWINCH);t.rd(.3);t.send("echo ab");return 25<len(t.ghost())<=30,t.ghost()
@test
def vi_mode(t):t.send("set -o vi\r").send("docker c").send("\t");return t.lines()[-1]=="$ docker compose up -d",t.lines()[-1]
@test
def ctrl_c_then_type(t):t.send("docker c").send("\x03").send("git s");return t.ghost()=="tatus" and t.lines()[-1]=="$ git status",t.lines()[-2:]
@test
def big_history(t):
    t.send("HISTSIZE=100000\r").send("history -s docker compose up -d; for i in {1..50000}; do history -s cmd $i x; done\r",2.5);n=time.time();os.write(t.fd,b"docker c")
    while not t.ghost().endswith("up -d") and time.time()-n<3:t.rd(.01)
    d=time.time()-n;return d<.2,"%.0f ms"%(d*1000)
@test
def term_change(t):t.send("TERM=xterm\r").send("echo ab").send("\t");l="".join(t.lines());return "END" in l and "<cdef" not in l,t.lines()[-2:]
@test
def fast_typing(t):t.send("echo 1; docker c\x15docker c\t");return t.lines()[-1]=="$ docker compose up -d",t.lines()[-1]
@test
def plain_c_locale(_):
    t=T(lang="C")
    try:
        t.send("PS1='\\[\\e]0;"+"t"*60+"\\a\\]\\[\\e[01;32m\\]me@pc\\[\\e[0m\\]:~$ '\r").send("echo ab");g=t.ghost();return len(g)==63,(len(g),t.lines()[-1])
    finally:t.close()
def go(f):
    t=T()
    try:ok,d=f(t);return f.__name__,ok,d
    except Exception as e:return f.__name__,False,repr(e)
    finally:t.close()
bad=0
with ThreadPoolExecutor(6) as ex:
    for n,ok,d in ex.map(go,tests):
        bad+=not ok;print("PASS" if ok else "FAIL",n,d if not ok or n=="big_history" else "")
print(len(tests)-bad,"of",len(tests))
t=T("plain");t.send("\x12").send("compose").send("\x1b[C");print("plain bash after ctrl+r:",t.lines()[-1]);t.close()
for rc in("plain","pred")*2:
    r=[]
    for _ in range(8):t=T(rc);r.append((t.ms,t.rss()));t.close()
    print(rc,"median ms %.1f rss kB %d"%(sorted(x[0] for x in r)[4],sorted(x[1] for x in r)[4]))
