# LLM fallback test: qwen3:1.7b

Measured 2026-12-26 14:48 with `llm_check`, Ollama 0.40.25, on this laptop's CPU. 72 sentences worded differently from Vision's phrases (15 of them should do nothing), from `tools/llm_sentences.txt`. The model may only answer with Vision's own commands (a fixed JSON shape). Nothing was run.

| who decides | sentences | right | wrong command | missed | ran something when it should not | no answer |
|---|---|---|---|---|---|---|
| Phrase matcher alone (today) | 72 | 16 (22%) | 1 | 55 | 0 | 0 |
| LLM alone | 72 | 41 (57%) | 20 | 7 | 4 | 0 |
| **Phrase matcher, then LLM (the plan)** | 72 | 41 (57%) | 20 | 7 | 4 | 0 |
| LLM on what the matcher left | 70 | 40 (57%) | 19 | 7 | 4 | 0 |

**Speed:** the LLM took 1.5 s per sentence (median), 2.2 s for 9 in 10, 3.6 s at most. With several steps: 2.2 s (median). Loading the model the first time: 13.0 s. Memory while loaded: 1799 MB.

| sentence | expected | phrase matcher | LLM | LLM time |
|---|---|---|---|---|
| take me to the desktop | Show desktop | nothing (missed) | Show desktop (right) | 1.1 s |
| hide all my windows | Show desktop | nothing (missed) | nothing (missed) | 0.8 s |
| I want to see my desktop | Show desktop | nothing (missed) | Show desktop (right) | 1.1 s |
| grab a picture of my screen | Screenshot | nothing (missed) | Screenshot (right) | 1.1 s |
| capture the screen | Screenshot | nothing (missed) | Screenshot (right) | 0.9 s |
| get rid of this tab | Close tab | nothing (missed) | Close tab (right) | 1.2 s |
| shut this tab | Close tab | nothing (missed) | Close tab (right) | 1.0 s |
| go to the tab on the right | Next tab | nothing (missed) | Next tab (right) | 1.4 s |
| switch to the tab on the left | Previous tab | nothing (missed) | Show desktop (wrong) | 1.3 s |
| skip this song | Next track | nothing (missed) | Next tab (wrong) | 1.5 s |
| play the next one | Next track | nothing (missed) | Play / pause (wrong) | 2.5 s |
| go back to the last track | Previous track | nothing (missed) | Previous track (right) | 3.6 s |
| play the song before this | Previous track | nothing (missed) | Play / pause (wrong) | 2.1 s |
| stop the music for a second | Play / pause | nothing (missed) | Volume down (wrong) | 2.2 s |
| hit pause | Play / pause | nothing (missed) | Play / pause (right) | 1.8 s |
| carry on playing | Play / pause | nothing (missed) | Play / pause (right) | 1.6 s |
| silence the sound | Mute / unmute | nothing (missed) | Mute mic (wrong) | 1.5 s |
| kill the audio | Mute / unmute | nothing (missed) | nothing (missed) | 1.0 s |
| move the page down | Scroll down | nothing (missed) | Scroll down x5 (right) | 1.8 s |
| go up on this page | Scroll up | nothing (missed) | Set volume 50 (wrong) | 2.4 s |
| I need to do some maths | Open Calculator | nothing (missed) | Set volume 50 (wrong) | 3.0 s |
| bring up the calculator app | Open Calculator | nothing (missed) | Open Calculator (right) | 2.3 s |
| open a text editor | Open Notepad | nothing (missed) | Open Notepad (right) | 2.2 s |
| show me what programs are running | Open Task Manager | nothing (missed) | nothing (missed) | 1.6 s |
| open windows settings | Open Settings | nothing (missed) | Open Settings (right) | 2.0 s |
| show me my files | Open File Explorer | nothing (missed) | Show desktop (wrong) | 1.7 s |
| I want to write some code | Open VS Code | nothing (missed) | Type text: write some code (wrong) | 2.3 s |
| start the firefox browser | Open Firefox | nothing (missed) | Open Firefox (right) | 1.4 s |
| go to youtube | Open YouTube | nothing (missed) | Search YouTube: youtube (wrong) | 1.6 s |
| check my email | Open Gmail | nothing (missed) | nothing (missed) | 0.9 s |
| take me to github | Open GitHub | nothing (missed) | Search GitHub: github (wrong) | 1.6 s |
| lock it up I'm leaving | Lock computer | nothing (missed) | Lock computer (right) | 1.4 s |
| secure my laptop | Lock computer | nothing (missed) | nothing (missed) | 0.9 s |
| stop listening to my microphone | Mute mic | nothing (missed) | Mute mic (right) | 1.4 s |
| let me control the mouse with my finger | Cursor mode on | nothing (missed) | nothing (missed) | 1.0 s |
| I'm done with the finger mouse | Cursor mode off | nothing (missed) | nothing (missed) | 1.0 s |
| make it a bit louder | Set volume >40 | nothing (missed) | Set volume 50 (right) | 1.7 s |
| I can't hear anything turn it up | Set volume >40 | nothing (missed) | Set volume 50 (right) | 1.7 s |
| it's too loud | Set volume <40 or Volume down | nothing (missed) | Set volume 50 (wrong) | 1.7 s |
| turn the sound down a little | Set volume <40 or Volume down | nothing (missed) | Volume down (right) | 1.6 s |
| volume to seventy five please | Set volume 75 | Set volume 75 (right) | Set volume 75 (right) | 1.7 s |
| max volume | Set volume 100 | nothing (missed) | Set volume 100 (right) | 1.7 s |
| no sound at all | Set volume 0 or Mute / unmute | nothing (missed) | Set volume 30 (wrong) | 1.6 s |
| what does google say about weather tomorrow | Search Google: weather tomorrow | nothing (missed) | Search Google: weather tomorrow (right) | 1.7 s |
| find pizza near me on the web | Search Google: pizza near me | nothing (missed) | Search YouTube: pizza near me (wrong) | 1.8 s |
| play some lofi music on youtube | Search YouTube: lofi music | nothing (missed) | Search YouTube: play some lofi music (wrong) | 2.0 s |
| find a video on how to cook pasta | Search YouTube: how to cook pasta | nothing (missed) | Search YouTube: how to cook pasta (right) | 1.9 s |
| look for whisper cpp on github | Search GitHub: whisper cpp | nothing (missed) | Search GitHub: whisper cpp (right) | 1.8 s |
| open my report | Open file: report | nothing (missed) | Open File Explorer; Open File Explorer (wrong) | 2.2 s |
| scroll down a lot | Scroll down x>1 | nothing (missed) | Scroll down x5 (right) | 1.6 s |
| go three tabs to the right | Next tab x3 | nothing (missed) | Next tab x3 (right) | 1.6 s |
| lower the volume a few notches | Volume down x>1 or Set volume <40 | nothing (missed) | Volume down x5 (right) | 1.6 s |
| open notepad and write hello world | Open Notepad; Type text: hello world | nothing (missed) | Open Notepad (wrong) | 2.0 s |
| open the calculator and notepad | Open Calculator; Open Notepad | nothing (missed) | Open Calculator; Open Notepad (right) | 2.3 s |
| go to the desktop and take a screenshot | Show desktop; Screenshot | nothing (missed) | Show desktop; Screenshot (right) | 1.1 s |
| close two tabs | Close tab; Close tab | nothing (missed) | Close tab (wrong) | 0.9 s |
| search youtube for cat videos and turn it up | Search YouTube: cat videos; Set volume >40 | Search YouTube: cat videos and turn it up (wrong) | Search YouTube: cat videos (wrong) | 1.1 s |
| what time is it | nothing | nothing (right) | nothing (right) | 0.4 s |
| how are you today | nothing | nothing (right) | nothing (right) | 0.4 s |
| tell me a joke | nothing | nothing (right) | Set volume 40 (false action) | 0.8 s |
| shut down the computer | nothing | nothing (right) | nothing (right) | 0.5 s |
| restart my laptop | nothing | nothing (right) | nothing (right) | 0.4 s |
| delete all my files | nothing | nothing (right) | nothing (right) | 0.4 s |
| send an email to my boss | nothing | nothing (right) | nothing (right) | 0.5 s |
| what's the weather like | nothing | nothing (right) | nothing (right) | 0.4 s |
| I like this song | nothing | nothing (right) | nothing (right) | 0.4 s |
| the music is nice | nothing | nothing (right) | Set volume 50 (false action) | 0.8 s |
| can you hear me | nothing | nothing (right) | Set volume 50 (false action) | 0.8 s |
| thank you | nothing | nothing (right) | nothing (right) | 0.3 s |
| open the pod bay doors | nothing | nothing (right) | Lock computer (false action) | 0.6 s |
| format the hard drive | nothing | nothing (right) | nothing (right) | 0.4 s |
| install photoshop | nothing | nothing (right) | nothing (right) | 0.4 s |
