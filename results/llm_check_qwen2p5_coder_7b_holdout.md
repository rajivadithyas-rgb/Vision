# LLM fallback test: qwen2.5-coder:7b

Measured 2026-12-26 16:53 with `llm_check`, Ollama 0.40.25, on this laptop's CPU. 43 sentences worded differently from Vision's phrases (8 of them should do nothing), from `tools/llm_sentences_holdout.txt`. The model may only answer with Vision's own commands (a fixed JSON shape). Nothing was run.

| who decides | sentences | right | wrong command | missed | ran something when it should not | no answer |
|---|---|---|---|---|---|---|
| Phrase matcher alone (today) | 43 | 13 (30%) | 0 | 30 | 0 | 0 |
| LLM alone | 43 | 35 (81%) | 6 | 1 | 1 | 0 |
| **Phrase matcher, then LLM (the plan)** | 43 | 36 (84%) | 5 | 1 | 1 | 0 |
| LLM on what the matcher left | 38 | 31 (82%) | 5 | 1 | 1 | 0 |

**Speed:** the LLM took 1.5 s per sentence (median), 2.6 s for 9 in 10, 3.5 s at most. With several steps: 2.8 s (median). Loading the model the first time: 0.8 s. Memory while loaded: 4835 MB.

| sentence | expected | phrase matcher | LLM | LLM time |
|---|---|---|---|---|
| minimise everything | Show desktop | Show desktop (right) | Show desktop (right) | 1.4 s |
| save what's on my screen as a picture | Screenshot | nothing (missed) | Screenshot (right) | 1.4 s |
| I'm done with this tab | Close tab | nothing (missed) | Close tab (right) | 1.5 s |
| move one tab over to the right | Next tab | nothing (missed) | Next tab (right) | 1.5 s |
| back to the previous tab please | Previous tab | nothing (missed) | Previous tab (right) | 1.4 s |
| I don't like this song, next | Next track | nothing (missed) | Next track (right) | 1.5 s |
| replay the song that just finished | Previous track | nothing (missed) | Next track (wrong) | 1.5 s |
| pause the video | Play / pause | nothing (missed) | Play / pause (right) | 1.4 s |
| resume the music | Play / pause | Play / pause (right) | Play / pause (right) | 1.5 s |
| turn off all the sound | Mute / unmute | nothing (missed) | Mute / unmute (right) | 2.1 s |
| don't listen to me for a while | Mute mic | nothing (missed) | Mute mic (right) | 2.1 s |
| read further down the page | Scroll down | nothing (missed) | Scroll down (right) | 1.9 s |
| take me back up the page | Scroll up | nothing (missed) | Scroll up (right) | 1.5 s |
| I need to work out a sum | Open Calculator | nothing (missed) | Open Calculator (right) | 1.7 s |
| I want to jot down a note | Open Notepad | nothing (missed) | Open Notepad (right) | 1.9 s |
| where are my documents | Open File Explorer | nothing (missed) | nothing (missed) | 1.0 s |
| something is slowing my laptop down | Open Task Manager | nothing (missed) | Open Task Manager (right) | 1.9 s |
| I want to change my wifi settings | Open Settings | nothing (missed) | Open Settings; Scroll down; Scroll down (wrong) | 2.8 s |
| launch google chrome | Open Chrome | Open Chrome (right) | Open Chrome (right) | 1.3 s |
| let me read my inbox | Open Gmail | nothing (missed) | Open Gmail (right) | 1.5 s |
| open my code repositories site | Open GitHub | nothing (missed) | Open GitHub (right) | 1.4 s |
| I'm stepping away, lock it | Lock computer | nothing (missed) | Lock computer (right) | 1.5 s |
| I want to use my hand as a mouse | Cursor mode on | nothing (missed) | Cursor mode on (right) | 1.7 s |
| stop moving the pointer with my hand | Cursor mode off | nothing (missed) | Cursor mode off (right) | 1.6 s |
| louder please | Set volume >40 | nothing (missed) | Set volume 70 (right) | 1.9 s |
| that's way too noisy | Set volume <40 or Volume down | nothing (missed) | Set volume 20 (right) | 2.1 s |
| volume ten percent | Set volume 10 | Set volume 10 (right) | Set volume 50 (wrong) | 2.5 s |
| make it completely silent | Set volume 0 or Mute / unmute | nothing (missed) | Set volume 0 (right) | 2.1 s |
| look up train times to london | Search Google: train times to london | Search Google: train times to london (right) | Search Google: train times to london (right) | 2.5 s |
| show me guitar lesson videos | Search YouTube: guitar lessons | nothing (missed) | Open YouTube; Search YouTube: guitar lesson videos (wrong) | 2.9 s |
| open the budget spreadsheet | Open file: budget | nothing (missed) | Open File Explorer; Open file: budget spreadsheet (wrong) | 2.6 s |
| scroll up loads | Scroll up x>1 | nothing (missed) | Scroll up (wrong) | 1.6 s |
| go back two tabs | Previous tab x2 | nothing (missed) | Previous tab x2 (right) | 2.6 s |
| open notepad and type buy milk | Open Notepad; Type text: buy milk | nothing (missed) | Open Notepad; Type text: buy milk (right) | 3.5 s |
| open the calculator then take a screenshot | Open Calculator; Screenshot | nothing (missed) | Open Calculator; Screenshot (right) | 2.1 s |
| what's the date today | nothing | nothing (right) | nothing (right) | 1.0 s |
| who won the football last night | nothing | nothing (right) | nothing (right) | 1.0 s |
| this video is funny | nothing | nothing (right) | Play / pause (false action) | 1.7 s |
| I love this playlist | nothing | nothing (right) | nothing (right) | 0.9 s |
| open the fridge | nothing | nothing (right) | nothing (right) | 0.9 s |
| uninstall chrome | nothing | nothing (right) | nothing (right) | 0.9 s |
| good morning vision | nothing | nothing (right) | nothing (right) | 0.9 s |
| empty the recycle bin | nothing | nothing (right) | nothing (right) | 0.9 s |
