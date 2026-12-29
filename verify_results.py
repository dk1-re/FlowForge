"""Check published MistRun timings, source digests and paired captures.

Run with Python 3.10+ from any directory. No game installation is needed.
"""
import json
import hashlib
from statistics import fmean
from math import floor
from pathlib import Path

ROOT = Path(__file__).resolve().parent


def read_report(name):
    return json.loads((ROOT / 'Review' / name).read_text(encoding='utf-8-sig'))


def verify_samples():
    results = read_report('Live.json')
    assert len(results) == 5
    for case, record in results.items():
        values = record['allFrameTimesMS'][record['skipFrames']:]
        expected = record['summary']
        assert len(values) == expected['samples'] and all(v > 0 for v in values)
        values.sort()
        x = (len(values)-1) * 0.95
        i = floor(x)
        ms = values[i] + (x-i)*(values[i+1]-values[i])
        fps = 1000 / fmean(values)
        assert abs(ms - expected['p95']) <= 0.000051
        assert abs(fps - expected['fps']) <= 0.0051
        print(f"{case} ({record['api']}, {record['dimensions']}): "
              f"{len(values)} samples | {fps:.2f} FPS | P95 {ms:.2f} ms")


def verify_source():
    entries = read_report('Source.json')['sourceVs30']
    assert len(entries) == 16
    for name, expected in entries.items():
        data = (ROOT / 'FlowForgeLab' / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            # A Windows checkout may change text line endings.
            lf = data.replace(b'\r\n', b'\n')
            assert expected in {hashlib.sha256(x).hexdigest()
                                for x in (lf, lf.replace(b'\n', b'\r\n'))}, name
    print('All 16 changed C++ / HLSL files match the measured source.')


if __name__ == '__main__':
    verify_samples()
    verify_source()
