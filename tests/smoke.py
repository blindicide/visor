import json
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

visor = sys.argv[1]


def probe(path):
    raw = subprocess.check_output([
        'ffprobe', '-v', 'error', '-of', 'json', '-count_frames', '-show_streams', path])
    return json.loads(raw)['streams']


with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / 'movie sample.mp4'
    output = Path(tmp) / 'result.mp4'
    subprocess.run(['ffmpeg', '-v', 'error', '-f', 'lavfi', '-i',
                    'testsrc2=size=1280x720:rate=24000/1001', '-f', 'lavfi', '-i',
                    'anullsrc=r=48000', '-t', '2.002', '-c:v', 'libx264', '-preset',
                    'ultrafast', '-colorspace', 'bt709', '-c:a', 'aac', source], check=True)
    subprocess.run([visor, 'convert', source, output, '--filter', 'visor'], check=True)
    original, audio = probe(source)
    result, copied = probe(output)
    assert (result['width'], result['height']) == (1920, 1080)
    assert result['nb_read_frames'] == original['nb_read_frames'] == '48'
    assert Fraction(result['avg_frame_rate']) == Fraction(24000, 1001)
    assert result['color_space'] == 'bt709'
    assert abs(float(result['duration']) - 2.002) <= Fraction(result['time_base'])
    assert copied['codec_name'] == audio['codec_name']
    for key in ('start_time', 'duration'):
        assert abs(float(result[key]) - float(copied[key])) < 0.023
    log = subprocess.check_output([visor, 'benchmark', source, '--seconds', '1',
                                   '--filter', 'lanczos'], text=True)
    assert 'frames=24 ' in log and 'scale_p95_ms=' in log
    assert subprocess.run([visor, 'convert', source, output]).returncode != 0
