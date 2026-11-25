#!/usr/bin/env python3
"""rig.py: both plain builds driven in step over the runtime's TCP debug server
(gbarecomp/TCP.md): frames, inputs, pictures, memory, save states.

    from rig import Pair
    with Pair(load='worldmap') as p:      # both games, the named state loaded
        p.press('A'); p.run(60)
        p.shot('after_a')                 # shots/after_a.png, USA left, Japan right
        p.dump('after_a')                 # atoe/runs/after_a, atoj/runs/after_a
        p.save('menu')                    # atoe/states/menu.state, atoj/states/...

`p.e` and `p.j` are the two games for when one needs its own inputs (the
Japanese text is shorter, so scenes run at different paces). Each session
works on its own copy of the USA save, never on the user's file.

Traps (KnightOfLodisRecomp's notes): the server takes ONE client, --load-state
does not compose with --tcp (states are loaded over the socket), and the port
only opens quickly with GBARECOMP_SELFHEAL_RECOMPILE=0.
"""
import json, os, shutil, socket, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
BIOS = os.path.join(HERE, '..', 'gbarecomp', 'bios', 'gba_bios.bin')
USA_SAVE = os.path.join(HERE, '..', 'KnightOfLodisRecomp', 'totkol.sav')
KEYS = {'A': 0, 'B': 1, 'SELECT': 2, 'START': 3, 'RIGHT': 4, 'LEFT': 5,
        'UP': 6, 'DOWN': 7, 'R': 8, 'L': 9}
GAMES = {
    'atoe': ('atoe/build-macos/AtoePlain', 'atoe/atoe.gba', 19850),
    'atoj': ('atoj/build-macos/AtojPlain', 'atoj/atoj.gba', 19851),
    # The FULL game (Knight of Lodis Recomp's own code) built for each region
    # in ../KnightOfLodisRecomp-jp: the same states, its own ports. Game(name,
    # env={...}) passes its switches (KOL_SHEET_DUMP, KOL_UNIT_DUMP, ...).
    'kol_atoe': ('../KnightOfLodisRecomp-jp/build/KnightOfLodisRecomp', 'atoe/atoe.gba', 19852),
    'kol_atoj': ('../KnightOfLodisRecomp-jp/build-atoj/KnightOfLodisRecomp-jp', 'atoj/atoj.gba', 19853),
}


def keyinput(*names):
    v = 0x3FF
    for n in names:
        v &= ~(1 << KEYS[n.upper()])
    return v


class Game:
    def __init__(self, name, save=USA_SAVE, port=None, env=None):
        exe, rom, default_port = GAMES[name]
        self.name = name
        self.dir = os.path.join(HERE, name[4:] if name.startswith('kol_') else name)
        self.port = port or default_port
        self.work = tempfile.mkdtemp(prefix='rig_%s_' % name)
        sav = os.path.join(self.work, 'game.sav')
        if save:
            shutil.copyfile(save, sav)
        env = dict(os.environ, GBARECOMP_SELFHEAL_RECOMPILE='0', **(env or {}))
        self.log = open(os.path.join(self.work, 'run.log'), 'w')
        self.proc = subprocess.Popen(
            [os.path.join(HERE, exe), '--rom', os.path.join(HERE, rom), '--bios', BIOS,
             '--save-path', sav, '--no-window', '--quiet', '--tcp', str(self.port)],
            cwd=self.work, env=env, stdout=self.log, stderr=subprocess.STDOUT)
        self.sock = None
        deadline = time.time() + 60
        while time.time() < deadline:
            try:
                self.sock = socket.create_connection(('127.0.0.1', self.port), timeout=2)
                break
            except OSError:
                if self.proc.poll() is not None:
                    raise RuntimeError('%s exited: see %s' % (name, self.work))
                time.sleep(0.2)
        if self.sock is None:
            raise RuntimeError('%s: the port never opened' % name)
        self.sock.settimeout(600)
        self.buf = b''

    def cmd(self, **kw):
        self.sock.sendall((json.dumps(kw) + '\n').encode())
        while b'\n' not in self.buf:
            chunk = self.sock.recv(1 << 20)
            if not chunk:
                raise RuntimeError('%s: the server closed the socket' % self.name)
            self.buf += chunk
        line, self.buf = self.buf.split(b'\n', 1)
        r = json.loads(line)
        if not r.get('ok'):
            raise RuntimeError('%s: %s -> %s' % (self.name, kw.get('cmd'), r))
        return r

    def run(self, n, *keys):
        """n frames with the named keys held (none: released)."""
        if n > 0:
            return self.cmd(cmd='run_frames', n=n, keyinput=keyinput(*keys))['frame']

    def press(self, key, hold=6, after=24):
        self.run(hold, key)
        self.run(after)

    def frame(self):
        return self.cmd(cmd='frame')['frame']

    def shot(self):
        from PIL import Image
        r = self.cmd(cmd='screenshot')
        return Image.frombytes('RGB', (r['w'], r['h']), bytes.fromhex(r['data']))

    def read(self, addr, n):
        which = 'read_ewram' if (addr >> 24) == 2 else 'read_iwram'
        return bytes.fromhex(self.cmd(cmd=which, addr=addr, len=n)['data'])

    def u8(self, addr):
        return self.read(addr, 1)[0]

    def u16(self, addr):
        return int.from_bytes(self.read(addr, 2), 'little')

    def u32(self, addr):
        return int.from_bytes(self.read(addr, 4), 'little')

    def dump(self, tag):
        d = os.path.join(self.dir, 'runs', tag)
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'ewram.bin'), 'wb').write(self.read(0x02000000, 256 * 1024))
        open(os.path.join(d, 'iwram.bin'), 'wb').write(self.read(0x03000000, 32 * 1024))
        self.shot().save(os.path.join(d, 'frame.png'))
        return d

    def state_path(self, name):
        d = os.path.join(self.dir, 'states')
        os.makedirs(d, exist_ok=True)
        return os.path.join(d, name + '.state')

    def save(self, name):
        self.cmd(cmd='savestate_save', path=self.state_path(name))

    def load(self, name):
        self.cmd(cmd='savestate_load', path=self.state_path(name))

    def close(self):
        try:
            self.cmd(cmd='quit')
        except Exception:
            pass
        try:
            self.proc.wait(timeout=10)
        except Exception:
            self.proc.kill()
        self.log.close()
        # Keep the coverage report of the session next to the game's runs.
        keep = os.path.join(self.dir, 'runs', 'rig_last')
        os.makedirs(keep, exist_ok=True)
        for f in os.listdir(self.work):
            if f.endswith('.frag') or f.endswith('.json') or f == 'run.log':
                shutil.copyfile(os.path.join(self.work, f), os.path.join(keep, f))
        shutil.rmtree(self.work, ignore_errors=True)


class Pair:
    """Both games; every call goes to both, in parallel."""

    def __init__(self, load=None, save=USA_SAVE):
        self.e = self.j = None
        out = {}

        def start(n):
            out[n] = Game(n, save=save)
        ts = [threading.Thread(target=start, args=(n,)) for n in ('atoe', 'atoj')]
        [t.start() for t in ts]
        [t.join() for t in ts]
        self.e, self.j = out.get('atoe'), out.get('atoj')
        if self.e is None or self.j is None:
            self.close()
            raise RuntimeError('a game did not start')
        if load:
            self.both(lambda g: g.load(load))

    def both(self, fn):
        res = {}

        def call(g):
            res[g.name] = fn(g)
        ts = [threading.Thread(target=call, args=(g,)) for g in (self.e, self.j)]
        [t.start() for t in ts]
        [t.join() for t in ts]
        if len(res) != 2:
            raise RuntimeError('a game failed')
        return res['atoe'], res['atoj']

    def run(self, n, *keys):
        return self.both(lambda g: g.run(n, *keys))

    def press(self, key, hold=6, after=24):
        return self.both(lambda g: g.press(key, hold, after))

    def shot(self, tag, scale=2):
        from PIL import Image
        a, b = self.both(lambda g: g.shot())
        w, h = a.width * scale, a.height * scale
        sheet = Image.new('RGB', (w * 2 + 6, h), (40, 40, 40))
        sheet.paste(a.resize((w, h), Image.NEAREST), (0, 0))
        sheet.paste(b.resize((w, h), Image.NEAREST), (w + 6, 0))
        d = os.path.join(HERE, 'shots')
        os.makedirs(d, exist_ok=True)
        path = os.path.join(d, tag + '.png')
        sheet.save(path)
        return path

    def dump(self, tag):
        return self.both(lambda g: g.dump(tag))

    def save(self, name):
        self.both(lambda g: g.save(name))

    def close(self):
        for g in (self.e, self.j):
            if g is not None:
                g.close()

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()


def sheet(tag, paths, cols=3):
    """Several Pair.shot pictures in one."""
    from PIL import Image
    ims = [Image.open(p) for p in paths]
    w, h = ims[0].size
    rows = (len(ims) + cols - 1) // cols
    out = Image.new('RGB', (cols * (w + 6), rows * (h + 6)), (10, 10, 10))
    for i, im in enumerate(ims):
        out.paste(im, ((i % cols) * (w + 6), (i // cols) * (h + 6)))
    path = os.path.join(HERE, 'shots', tag + '.png')
    out.save(path)
    return path
