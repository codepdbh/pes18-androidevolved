"""PES18-NX (2026-12-22): the boot splash's still layers, drawn by the user's own page (source.html: the channel-flip CRT splash) in a headless
Edge / Chrome at 1.5 times its 1280x720 size (1080 lines), one PNG a layer into app/bootsplash/. The motion (the power-on, the snow, the
flips, the fades) is app/src/pes18_boot_splash.cpp's. Run again after a change of the page:

    python tools/bootsplash/export.py [browser.exe]"""
import base64, os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'app', 'bootsplash')
BROWSERS = [r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Google\Chrome\Application\chrome.exe']
html = open(os.path.join(HERE, 'source.html'), encoding='utf-8').read()
hook = "      window.addEventListener('DOMContentLoaded', init);"
assert html.count(hook) == 1
JS = r'''
      window.addEventListener('DOMContentLoaded', function () {
        var K = 1.5, out = [];
        // Shadows ignore a canvas's scale: scaled here.
        ['shadowBlur', 'shadowOffsetY'].forEach(function (p) {
          var d = Object.getOwnPropertyDescriptor(CanvasRenderingContext2D.prototype, p);
          Object.defineProperty(CanvasRenderingContext2D.prototype, p, { get: d.get, set: function (v) { d.set.call(this, v * K); } });
        });
        function make(w, h) {
          var c = document.createElement('canvas'); c.width = Math.round(w * K); c.height = Math.round(h * K);
          var x = c.getContext('2d'); x.scale(K, K); return [c, x];
        }
        // The page's own caches at K: every canvas it makes is made larger and scaled.
        var create = document.createElement.bind(document);
        document.createElement = function (n) {
          var c = create(n);
          if (n === 'canvas') {
            var g = c.getContext.bind(c);
            c.getContext = function (t) { c.width = c.width * K; c.height = c.height * K; var x = g(t); x.scale(K, K); return x; };
          }
          return c;
        };
        initBezelCache(); initGlassCache();
        document.createElement = create;
        // The bezel with the tube's opening cut out: it is drawn over the picture.
        bctx.globalCompositeOperation = 'destination-out';
        roundedRectPath(bctx, TUBE_X, TUBE_Y, TUBE_W, TUBE_H, TUBE_R); bctx.fillStyle = '#000'; bctx.fill();
        function save(name, canvas) { out.push(name + ' ' + canvas.toDataURL('image/png')); }
        save('bezel', bezelCanvas); save('glass', glassCanvas);
        state.copy = Object.assign({}, PRESETS.PES);
        // A channel's text alone: its background and the progress line (drawn live) left out.
        function text(name, draw, t) {
          var m = make(TUBE_W, TUBE_H), x = m[1], fr = x.fillRect.bind(x);
          x.fillRect = function (a, b, w, h) { if ((w === TUBE_W && h === TUBE_H) || b === TUBE_H - 22) return; fr(a, b, w, h); };
          state.showOsd = false; draw(x, t); save(name, m[0]);
        }
        text('intro', drawCH02Intro, 1.30); text('creator', drawCH03Creator, 3.30); text('legal', drawCH04Legal, 6.10);
        state.showOsd = true;
        ['CH 02', 'CH 03', 'CH 04'].forEach(function (l, i) { var m = make(TUBE_W, TUBE_H); drawChannelOSD(m[1], l, 0.5, 1.3); save('osd' + (i + 2), m[0]); });
        // The two channels' soft backgrounds, a quarter of the size.
        [['bg2', '#101218'], ['bg3', '#11141c']].forEach(function (b) {
          var c = create('canvas'); c.width = TUBE_W / 4; c.height = TUBE_H / 4; var x = c.getContext('2d'); x.scale(0.25, 0.25);
          var g = x.createRadialGradient(TUBE_W / 2, TUBE_H / 2, 70, TUBE_W / 2, TUBE_H / 2, TUBE_W * 0.7);
          g.addColorStop(0, b[1]); g.addColorStop(1, '#06070a'); x.fillStyle = g; x.fillRect(0, 0, TUBE_W, TUBE_H); save(b[0], c);
        });
        // The scanlines (black) and the aperture grille (white) at full strength: a strip each, stretched over the tube.
        var sl = make(4, TUBE_H); for (var y = 1; y < TUBE_H; y += 3) { sl[1].fillStyle = '#000'; sl[1].fillRect(0, y, 4, 1); } save('scan', sl[0]);
        var gr = make(TUBE_W, 4); for (var x2 = 0; x2 < TUBE_W; x2 += 6) { gr[1].fillStyle = '#fff'; gr[1].fillRect(x2, 0, 1, 4); } save('grille', gr[0]);
        document.body.innerHTML = '<pre id="layers"></pre>'; document.getElementById('layers').textContent = out.join('\n');
      });'''
with tempfile.TemporaryDirectory() as tmp:
    page = os.path.join(tmp, 'page.html')
    open(page, 'w', encoding='utf-8').write(html.replace(hook, JS))
    exe = sys.argv[1] if len(sys.argv) > 1 else next(b for b in BROWSERS if os.path.exists(b))
    dom = subprocess.run([exe, '--headless=new', '--disable-gpu', '--no-first-run', '--user-data-dir=' + os.path.join(tmp, 'p'), '--virtual-time-budget=4000',
                          '--dump-dom', 'file:///' + page.replace(os.sep, '/')], capture_output=True, text=True, encoding='utf-8').stdout
os.makedirs(OUT, exist_ok=True)
import io
WHOLE = ('bezel', 'glass', 'bg2', 'bg3', 'scan', 'grille')
layers = []
from PIL import Image
for name, data in re.findall(r'^(?:.*<pre id="layers">)?(\w+) data:image/png;base64,([A-Za-z0-9+/=]+)', dom, re.M):
    im = Image.open(io.BytesIO(base64.b64decode(data))).convert('RGBA')
    box = im.getchannel('A').getbbox() if name not in WHOLE else (0, 0) + im.size
    im = im.crop(box)
    im.save(os.path.join(OUT, name + '.png'), optimize=True)
    layers.append((name, box[0], box[1], im.width, im.height))
    print('%-8s at %4d,%4d size %4dx%4d  %7d bytes' % (name, box[0], box[1], im.width, im.height, os.path.getsize(os.path.join(OUT, name + '.png'))))
# Name, place and size in pixels at 1.5: the bezel in the screen, the rest in the tube.
open(os.path.join(OUT, 'layers.inc'), 'w', newline='\n').write(
    '// tools/bootsplash/export.py\n' + ''.join('SPLASH_LAYER(%s, %d, %d, %d, %d)\n' % l for l in layers))
assert len(layers) == 12, 'layers missing: the browser drew %d of 12' % len(layers)
