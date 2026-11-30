import asyncio
from playwright.async_api import async_playwright
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        pg = await b.new_page(viewport={'width': 390, 'height': 844}, device_scale_factor=1)
        await pg.goto('http://127.0.0.1:8765/index.html')
        await pg.click('#demo')
        await pg.wait_for_function("!document.getElementById('go').disabled", timeout=60000)
        await pg.click('#go')
        await pg.wait_for_selector('#results:not([hidden])', timeout=300000)
        await pg.wait_for_timeout(800)
        sw = await pg.evaluate("document.documentElement.scrollWidth")
        print('scrollWidth', sw)
        await pg.screenshot(path='/tmp/gm_mobile.png', full_page=True)
        await b.close()
asyncio.run(main())
