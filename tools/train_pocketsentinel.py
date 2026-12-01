"""Train the small observation-conditioned recurrent decoder and export float32 SD assets."""
from pathlib import Path
import numpy as np

# Each condition describes a fact established by a diagnostic function.
examples = [
    "free heap counts the bytes currently available for allocation",
    "mounted media is available and card size gives its total capacity",
    "the station has a wireless connection and rssi measures received signal strength",
    "the station currently has no wireless connection",
    "these records describe previously saved fixture checks",
    "no exercise report was available to read",
    "the storage diagnostic could not access the card",
    "the report reader could not retrieve the requested records",
]
tokens = ["<end>"] + sorted(set(" ".join(examples).split()))
vocab, hidden = len(tokens), 24
rng = np.random.default_rng(17)
embedding, recurrence, output = [
    rng.normal(0, .12, shape) for shape in
    [(vocab + len(examples), hidden), (hidden, hidden), (vocab, hidden)]
]
params = [embedding, recurrence, output]
moments = [np.zeros_like(p) for p in params]
variances = [np.zeros_like(p) for p in params]
sequences = [[tokens.index(w) for w in sentence.split()] + [0] for sentence in examples]
for step in range(1, 501):
    gradients = [np.zeros_like(p) for p in params]
    for condition, targets in enumerate(sequences):
        inputs = [vocab + condition] + targets[:-1]
        states = [np.zeros(hidden)]
        for token in inputs:
            states.append(np.tanh(embedding[token] + recurrence @ states[-1]))
        carry = np.zeros(hidden)
        for i in reversed(range(len(inputs))):
            logits = output @ states[i + 1]
            prob = np.exp(logits - logits.max())
            prob /= prob.sum()
            prob[targets[i]] -= 1
            gradients[2] += np.outer(prob, states[i + 1])
            delta = (output.T @ prob + carry) * (1 - states[i + 1] ** 2)
            gradients[0][inputs[i]] += delta
            gradients[1] += np.outer(delta, states[i])
            carry = recurrence.T @ delta
    for p, g, m, v in zip(params, gradients, moments, variances):
        m *= .9
        m += .1 * g
        v *= .999
        v += .001 * g * g
        p -= .015 * (m / (1 - .9**step)) / (np.sqrt(v / (1 - .999**step)) + 1e-8)
folder = Path(__file__).resolve().parents[1] / "sd_files/pocketsentinel"
folder.mkdir(parents=True, exist_ok=True)
weights = b"".join(p.astype("<f4").tobytes() for p in params)
(folder / "weights.bin").write_bytes(weights)
(folder / "tokens.txt").write_text("\n".join(tokens) + "\n")
for condition, targets in enumerate(sequences):
    state = np.zeros(hidden, dtype=np.float32)
    token = vocab + condition
    for target in targets:
        state = np.tanh(embedding[token].astype("f4") + recurrence.astype("f4") @ state)
        token = int((output.astype("f4") @ state).argmax())
        assert token == target, (condition, token, target)
print(f"Verified {len(examples)} decoding paths, {vocab} tokens, {len(weights)} weight bytes")
