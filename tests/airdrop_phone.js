// The phone's side of AirDrop in a real browser, against `airdrop_test.exe serve <folder>`:
//   node tests/airdrop_phone.js <folder> <command that runs the .exe>...
const { chromium, devices } = require('playwright');
const fs = require('fs'), path = require('path'), { spawn } = require('child_process'), crypto = require('crypto'), assert = require('assert');
(async () => {
  const [folder, ...command] = process.argv.slice(2), at = name => path.join(folder, name), until = async (what, f) => { for (let i = 0; i < 400; i++) { const v = await f(); if (v) return v; await new Promise(d => setTimeout(d, 50)); } throw new Error('waited for ' + what); };
  fs.rmSync(folder, { recursive: true, force: true }), fs.mkdirSync(folder, { recursive: true });
  const program = spawn(command[0], [...command.slice(1), 'serve', folder.startsWith('/') ? 'Z:' + folder.replace(/\//g, '\\') : folder], { stdio: 'inherit' });
  const browser = await chromium.launch();
  try {
    const link = await until('the link', () => fs.existsSync(at('link.txt')) && fs.readFileSync(at('link.txt'), 'utf8'));
    for (const locale of ['pl-PL', 'en-US']) {
      const context = await browser.newContext({ ...devices['iPhone 13'], locale, colorScheme: locale === 'pl-PL' ? 'dark' : 'light', acceptDownloads: true }), page = await context.newPage(), wrong = [];
      page.setDefaultTimeout(12000);
      page.on('pageerror', e => wrong.push(e.message)), page.on('console', m => m.type() === 'error' && !/404/.test(m.text()) && wrong.push(m.text()));
      const shot = name => process.env.SHOTS && page.screenshot({ path: path.join(process.env.SHOTS, `${name}-${locale}.png`) });
      await page.goto(link);
      await page.waitForFunction(() => seen && !document.getElementById('photos').hidden);
      await shot('ready');
      // Several files, one bigger than a piece, and one with a hostile name.
      const big = crypto.randomBytes((5 << 20) + 123), picture = Buffer.from(await page.evaluate(() => { const c = document.createElement('canvas'); c.width = 400, c.height = 300; const p = c.getContext('2d'); p.fillStyle = '#2b62d9', p.fillRect(0, 0, 400, 150), p.fillStyle = '#7fd0d8', p.fillRect(0, 150, 400, 150); return c.toDataURL('image/png').split(',')[1]; }), 'base64');
      await page.setInputFiles('#fromPhotos', [{ name: 'Zachód słońca.png', mimeType: 'image/png', buffer: picture }, { name: `film ${locale}.mov`, mimeType: 'video/quicktime', buffer: big }, { name: 'pusty.txt', mimeType: 'text/plain', buffer: Buffer.alloc(0) }]);
      await page.waitForFunction(() => /Wysłano\.|Sent\./.test(document.getElementById('what').textContent));
      await shot('sent');
      assert(fs.readFileSync(at('asked.txt'), 'utf8').startsWith('iPhone|Zachód słońca.png|3|') && fs.readFileSync(at('asked.txt'), 'utf8').endsWith('|1'));
      assert(fs.readFileSync(at(`film ${locale}.mov`)).equals(big) && fs.readFileSync(at('Zachód słońca.png')).equals(picture) && fs.statSync(at('pusty.txt')).size === 0);
      // Said no.
      await page.setInputFiles('#fromFiles', [{ name: 'nie.txt', mimeType: 'text/plain', buffer: Buffer.from('x') }]);
      await page.waitForFunction(() => /Odrzucono|Declined/.test(document.getElementById('what').textContent));
      assert(!fs.existsSync(at('nie.txt')));
      if (locale === 'pl-PL') {
        fs.writeFileSync(at('zdjęcie.png'), picture), fs.writeFileSync(at('duzy.bin'), big), fs.writeFileSync(at('offer'), '');
        await page.waitForSelector('#shade:not([hidden])');
        await page.waitForSelector('#ask canvas:not([hidden])');
        await shot('asks');
        await page.click('#yes');
        await until('the end of it', () => fs.existsSync(at('offered.txt')) && fs.readFileSync(at('offered.txt'), 'utf8') === '2');
        await page.waitForFunction(() => document.querySelectorAll('.item').length === 2);
        await page.waitForTimeout(300);
        await page.evaluate(() => document.getElementById('received').scrollIntoView());
        await shot('received');
        const [download] = await Promise.all([page.waitForEvent('download'), page.click('.item:first-child a')]);
        assert(download.suggestedFilename() === 'duzy.bin' && fs.readFileSync(await download.path()).equals(big));
      }
      assert.deepStrictEqual(wrong, []);
      await context.close();
    }
    // Without the code there's nothing to see, and nothing to ask with.
    const page = await (await browser.newContext()).newPage();
    await page.goto(link.split('#')[0]);
    await page.waitForTimeout(300);
    assert(await page.evaluate(() => !main && !seen && document.getElementById('photos').hidden));
    await page.goto(link.slice(0, -5) + 'AAAAA'), await page.reload();
    await page.waitForFunction(() => /no longer works/.test(document.getElementById('what').textContent));
    console.log('OK');
  } finally {
    fs.writeFileSync(at('stop'), '');
    await browser.close();
    program.kill();
  }
})().catch(e => { console.error('FAILED', e); process.exit(1); });
