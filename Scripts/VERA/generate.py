from pathlib import Path
import numpy as np, onnxruntime as rt, soundfile as sf, time, sys
from tokenizers import Tokenizer
import subprocess as sp

root = Path(sys.prefix)
job = Path(sys.argv[1])
out = job.parent
(out / "Dry").mkdir(exist_ok=True)
ff = str(root / "ffmpeg.exe")
noise = str(root / "room.wav")


def mix(name):
    src = out / "Dry" / (name + ".wav")
    x, sr = sf.read(src)
    gain = -30.5 - 20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-8)
    f = r"[0:a]aresample=48000,volume=GAINdB,apad=pad_dur=0.32,aformat=channel_layouts=mono,highpass=f=210,lowpass=f=7100,equalizer=f=1750:t=q:w=1.25:g=3,acompressor=threshold=0.09:ratio=2.4:attack=7:release=90,asplit=3[main][l][r];[main]pan=stereo|c0=c0|c1=c0[m];[l]aecho=0.8:0.9:21|43|71|101|137|181|233|293:0.40|0.26|0.21|0.16|0.13|0.10|0.06|0.03,lowpass=f=4100[ll];[r]aecho=0.8:0.9:29|51|63|115|149|193|211|271:0.38|0.28|0.21|0.16|0.13|0.10|0.06|0.03,lowpass=f=4100[rr];[ll][rr]join=inputs=2:channel_layout=stereo[room];[1:a]volume=13dB,highpass=f=120,afade=t=out:st=FADE:d=0.06[n];[m][room][n]amix=inputs=3:duration=first:normalize=0:weights=0.45 0.78 1,volume=1dB[out]".replace(
        "GAIN", str(gain)
    ).replace("FADE", str(len(x) / sr + 0.25))
    sp.run(
        [
            ff,
            "-y",
            "-v",
            "error",
            "-i",
            str(src),
            "-i",
            noise,
            "-filter_complex",
            f,
            "-map",
            "[out]",
            "-ar",
            "48000",
            str(out / (name + ".partial.wav")),
        ],
        check=True,
    )

    (out / (name + ".partial.wav")).replace(out / (name + ".wav"))


tok = Tokenizer.from_file(str(root / "tokenizer.json"))
opts = rt.SessionOptions()
opts.intra_op_num_threads = 6


def load(name):
    return rt.InferenceSession(
        str(root / "onnx" / (name + ".onnx")), opts, providers=["CPUExecutionProvider"]
    )


wav, sr = sf.read(root / "reference.wav", dtype="float32")
assert sr == 24000
cond, pr, vec, feat = load("speech_encoder").run(None, {"audio_values": wav[None, :]})
emb = load("embed_tokens")
lm = load("language_model_q4")
dec = load("conditional_decoder")


def generate(line):
    name, e, txt = line.split("|", 2)
    assert name.isascii() and name.replace("_", "").isalnum()
    start = time.time()
    ids = np.array([tok.encode(txt).ids], np.int64)
    pos = np.where(ids >= 6561, 0, np.arange(ids.size)[None, :] - 1)
    cache = {
        k.name: np.empty((1, 16, 0, 64), np.float32)
        for k in lm.get_inputs()
        if k.name.startswith("past")
    }
    seq = [6561]
    for i in range(265):
        x = emb.run(
            None,
            dict(
                input_ids=ids,
                position_ids=pos,
                exaggeration=np.array([float(e)], np.float32),
            ),
        )[0]
        if not i:
            x = np.concatenate((cond, x), axis=1)
            n = x.shape[1]
        logits, *past = lm.run(
            None,
            dict(
                inputs_embeds=x, attention_mask=np.ones((1, n + i), np.int64), **cache
            ),
        )
        cache = dict(zip(cache, past))
        l = logits[0, -1]
        l[seq] = np.where(l[seq] < 0, l[seq] * 1.2, l[seq] / 1.2)
        t = int(l.argmax())
        if t == 6562:
            break
        seq.append(t)
        ids = np.array([[t]], np.int64)
        pos = np.array([[i + 1]], np.int64)
    else:
        raise ValueError("Line too long: " + name)
    y = dec.run(
        None,
        dict(
            speech_tokens=np.concatenate((pr, np.array([seq[1:]], np.int64)), axis=1),
            speaker_embeddings=vec,
            speaker_features=feat,
        ),
    )[0].flatten()
    sf.write(out / "Dry" / (name + ".wav"), y, 24000)
    print(name, len(y) / 24000, time.time() - start, np.max(abs(y)), flush=True)

    mix(name)


failed = False
for line in job.read_text(encoding="utf-8-sig").splitlines():
    try:
        generate(line)
    except Exception as error:
        failed = True
        print(line.split("|")[0], repr(error), flush=True)
sys.exit(int(failed))
