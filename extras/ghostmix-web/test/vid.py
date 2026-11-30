import asyncio
from playwright.async_api import async_playwright
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        pg = await b.new_page()
        await pg.goto('http://127.0.0.1:8765/index.html')
        for f in ['test.mp4','test.mov','test.webm','test.mkv']:
            r = await pg.evaluate("""async (f) => { try { const buf = await (await fetch(f)).arrayBuffer(); const ab = await new OfflineAudioContext(2,1,44100).decodeAudioData(buf); return 'ok '+ab.duration.toFixed(2)+'s ch'+ab.numberOfChannels; } catch(e) { return 'FAIL '+e.message; } }""", f)
            print(f, r)
        await b.close()
asyncio.run(main())
