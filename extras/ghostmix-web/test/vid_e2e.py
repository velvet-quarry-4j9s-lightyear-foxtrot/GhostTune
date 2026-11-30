import asyncio, subprocess
from playwright.async_api import async_playwright
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        pg = await b.new_page(viewport={'width':1280,'height':900}, accept_downloads=True)
        logs=[]; pg.on('pageerror', lambda e: logs.append('PAGEERROR '+str(e)))
        await pg.goto('http://127.0.0.1:8765/index.html')
        await pg.set_input_files('#vfile', ['dist/test.mp4','dist/test.mov','dist/test.webm'])
        await pg.wait_for_function("document.querySelectorAll('#vlist .vitem button').length>=9", timeout=60000)
        print([await e.text_content() for e in await pg.query_selector_all('#vlist .sub')])
        await pg.select_option('#vfmt','mp3-320')
        async with pg.expect_download() as d: await pg.click('#vlist .vitem:nth-child(1) button:has-text("Download")')
        dd = await d.value; await dd.save_as('/tmp/v1.mp3'); print('dl', dd.suggested_filename)
        await pg.select_option('#vfmt','wav24'); await pg.select_option('#vnorm','lufs')
        async with pg.expect_download() as d: await pg.click('#vall')
        dd = await d.value; await dd.save_as('/tmp/vall.zip'); print('dl', dd.suggested_filename)
        await pg.click('#vlist .vitem:nth-child(2) button:has-text("Add to session")')
        await pg.wait_for_function("document.querySelectorAll('#tracks tbody tr').length===1 && !document.getElementById('go').disabled", timeout=60000)
        print('session role:', await pg.eval_on_selector('#tracks select','e=>e.value'), '| go:', await pg.text_content('#go'))
        await pg.screenshot(path='/tmp/vid_ui.png', full_page=True)
        print(logs or 'no page errors')
        await b.close()
asyncio.run(main())
