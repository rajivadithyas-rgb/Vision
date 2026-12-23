# Voice accuracy runs

`accuracy_test`: 17 commands x 2 repetitions (34 trials) and 6 ordinary sentences x 2 (12 trials). One speaker, whisper `base.en`, 4 threads, CPU. Commands were never executed.

| Run | Setup | Correct | Wrong command | Missed | False triggers |
|---|---|---|---|---|---|
| 1 | Said "Hey Vision, ...", first filter (speech-confidence cut-off 0.50, no aliases) | 12/34 (35%) | 0 | 22 | 0/12 |
| 2 | Command only, cut-off lowered to 0.30, a few aliases added | 21/34 (62%) | 0 | 13 | 0/12 |
| 3 | Same as 2 plus the command list given to whisper (`--prompt`) | 31/34 (91%) | 0 | 3 | 0/12 |

Whisper time per utterance: median about 1.26 s (run 2), 1.34 s (run 3); p95 about 1.33 s and 1.53 s.

How much to trust this: the sample is small (31/34 is consistent with a true rate of roughly 77-97%), one speaker, a possible practice effect between runs 2 and 3, and the aliases were added after run 1. The microphone was not recorded.

The raw CSV files (`run2_plain.csv`, `run3_prompt.csv`) were lost, so only these summary numbers remain. To produce new evidence:

```
.\build\Release\accuracy_test.exe models\ggml-base.en.bin 4 --prompt --hard --reps 5 --out results\run4_hard.csv
```

Save each run into this folder under a descriptive name and commit it.
