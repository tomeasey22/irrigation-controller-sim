#!/usr/bin/env python3
"""Checks that the browser simulator's JavaScript port behaves exactly like the
C++ firmware: each recorded serial session is replayed in a headless browser and
its output must match the .expected file byte for byte.

Usage: python3 tests/web/check_equivalence.py      (needs: pip install playwright; playwright install chromium)
"""
import asyncio
import difflib
import pathlib
import sys

from playwright.async_api import async_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
SESSIONS = ["basic", "extended"]

REPLAY = r"""(lines) => {
  const {Controller, Comms, SimHal} = window.mwSim;
  const h = new SimHal(); h.persist = false; h.wind = 0;
  const c = new Controller(h); h.ctl = c; const m = new Comms(c); c.begin();
  let o = '';
  for (const l of lines) {
    if (!l || l[0] === '#') continue;
    if (l.length > 79) { o += '{"err":"line too long"}\n'; continue; }
    o += '> ' + l + '\n';
    let x;
    if ((x = /^ADV (\d+)$/.exec(l))) { for (let i = 0; i < +x[1] * 10; i++) { h.ms += 100; c.update(); } continue; }
    if ((x = /^RAIN (\d+)$/.exec(l))) { h.inp[0] = x[1] !== '0'; continue; }
    if ((x = /^WIND (\d+)$/.exec(l))) { h.wind = +x[1]; continue; }
    if ((x = /^EXTRA (\d+)$/.exec(l))) { h.extraMls = +x[1]; continue; }
    if ((x = /^FSCALE (\d+)$/.exec(l))) { h.flowScalePct = +x[1]; continue; }
    if ((x = /^SUSP (\d+)$/.exec(l))) { h.inp[1] = x[1] !== '0'; continue; }
    if ((x = /^STIN (\d+)$/.exec(l))) { h.inp[2] = x[1] !== '0'; continue; }
    o += m.handleLine(l) + '\n';
  }
  return o;
}"""


async def main() -> int:
    failed = 0
    async with async_playwright() as p:
        browser = await p.chromium.launch()
        page = await browser.new_page()
        errors = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        await page.goto((ROOT / "web" / "index.html").as_uri())
        await page.wait_for_function("window.mwSim !== undefined")
        for name in SESSIONS:
            lines = (ROOT / "tests" / "sessions" / f"{name}.txt").read_text().splitlines()
            expected = (ROOT / "tests" / "sessions" / f"{name}.expected").read_text()
            actual = await page.evaluate(REPLAY, lines)
            if actual == expected:
                print(f"ok    {name}: browser output matches the C++ recording")
            else:
                failed += 1
                print(f"FAIL  {name}:")
                sys.stdout.writelines(list(difflib.unified_diff(
                    expected.splitlines(True), actual.splitlines(True), "c++", "browser"))[:40])
        await browser.close()
    if errors:
        print("page errors:", errors)
        failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
