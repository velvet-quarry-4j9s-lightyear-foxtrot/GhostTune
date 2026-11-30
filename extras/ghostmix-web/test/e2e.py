import asyncio, time, sys
from playwright.async_api import async_playwright
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 1280, 'height': 900}, accept_downloads=True)
        logs = []
        pg.on('console', lambda m: logs.append(f'{m.type}: {m.text}'))
        pg.on('pageerror', lambda e: logs.append(f'PAGEERROR: {e}'))
        await pg.goto('http://127.0.0.1:8765/index.html')
        await pg.screenshot(path='/tmp/gm_empty.png', full_page=False)
        await pg.click('#demo')
        await pg.wait_for_function("document.querySelectorAll('#tracks tbody tr').length===7 && !document.getElementById('go').disabled", timeout=60000)
        roles = await pg.eval_on_selector_all('#tracks select', 'els=>els.map(e=>e.value)')
        print('roles', roles)
        t0 = time.time()
        await pg.click('#go')
        await pg.wait_for_selector('#results:not([hidden])', timeout=300000)
        print('mix+master took %.1fs' % (time.time() - t0))
        print('status:', await pg.text_content('#status'))
        print('meters:', (await pg.text_content('#meters')))
        await pg.wait_for_timeout(800)
        await pg.screenshot(path='/tmp/gm_result.png', full_page=True)
        # play / A-B
        await pg.click('#play'); await pg.wait_for_timeout(700); await pg.click('#abA'); await pg.wait_for_timeout(500); await pg.click('#play')
        print('time:', await pg.text_content('#time'))
        # macro tweak -> remaster
        await pg.fill('#m_air', '2'); await pg.dispatch_event('#m_air', 'input')
        await pg.wait_for_function("document.getElementById('status').textContent.startsWith('Done')", timeout=120000)
        print('after air+2:', await pg.text_content('#status'))
        # export master24 (falls back to <a download> outside claude.ai)
        async with pg.expect_download(timeout=120000) as dl:
            await pg.click('button[data-x=master24]')
        d = await dl.value
        await d.save_as('/tmp/gm_master.zip'); print('download:', d.suggested_filename)
        async with pg.expect_download(timeout=300000) as dl2:
            await pg.click('button[data-x=stems]')
        d2 = await dl2.value
        await d2.save_as('/tmp/gm_stems.zip'); print('download:', d2.suggested_filename)
        print('\n'.join(l for l in logs if 'error' in l.lower() or 'PAGEERROR' in l) or 'no console errors')
        await b.close()
asyncio.run(main())
