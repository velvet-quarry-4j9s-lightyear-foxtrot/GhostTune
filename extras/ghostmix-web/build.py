import pathlib
src = pathlib.Path(__file__).parent / 'src'
t = (src / 'template.html').read_text()
for key, f in (('/*LAME*/', 'lame.min.js'), ('/*ENGINE*/', 'engine.js'), ('/*WORKER*/', 'worker.js'), ('/*APP*/', 'app.js')):
    code = (src / f).read_text()
    assert '</script' not in code.lower(), f
    t = t.replace(key, code, 1)
out = pathlib.Path(__file__).parent / 'dist' / 'index.html'
out.parent.mkdir(exist_ok=True)
out.write_text(t)
print(out, len(t) // 1024, 'KB')
