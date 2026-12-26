# LLM fallback test: qwen2.5-coder:7b

Measured 2026-12-26 12:59 with `llm_check`, Ollama 0.40.25, on this laptop's CPU. 72 sentences worded differently from Vision's phrases (15 of them should do nothing), from `tools/llm_sentences.txt`. The model may only answer with Vision's own commands (a fixed JSON shape). Nothing was run.

| who decides | sentences | right | wrong command | missed | ran something when it should not | no answer |
|---|---|---|---|---|---|---|
| Phrase matcher alone (today) | 72 | 16 (22%) | 1 | 55 | 0 | 0 |
| LLM alone | 72 | 59 (82%) | 8 | 3 | 2 | 0 |
| **Phrase matcher, then LLM (the plan)** | 72 | 58 (81%) | 9 | 3 | 2 | 0 |
| LLM on what the matcher left | 70 | 57 (81%) | 8 | 3 | 2 | 0 |

**Speed:** the LLM took 1.6 s per sentence (median), 2.3 s for 9 in 10, 3.5 s at most. With several steps: 3.0 s (median). Loading the model the first time: 15.9 s. Memory while loaded: 4835 MB.

| sentence | expected | phrase matcher | LLM | LLM time |
|---|---|---|---|---|
| take me to the desktop | Show desktop | nothing (missed) | Show desktop (right) | 1.5 s |
| hide all my windows | Show desktop | nothing (missed) | Show desktop (right) | 1.5 s |
| I want to see my desktop | Show desktop | nothing (missed) | Show desktop (right) | 1.6 s |
| grab a picture of my screen | Screenshot | nothing (missed) | Screenshot (right) | 1.5 s |
| capture the screen | Screenshot | nothing (missed) | Screenshot (right) | 1.4 s |
| get rid of this tab | Close tab | nothing (missed) | Close tab (right) | 1.6 s |
| shut this tab | Close tab | nothing (missed) | Close tab (right) | 1.5 s |
| go to the tab on the right | Next tab | nothing (missed) | Next tab (right) | 1.6 s |
| switch to the tab on the left | Previous tab | nothing (missed) | Previous tab (right) | 1.6 s |
| skip this song | Next track | nothing (missed) | Next track (right) | 1.5 s |
| play the next one | Next track | nothing (missed) | Next track (right) | 1.5 s |
| go back to the last track | Previous track | nothing (missed) | Previous track (right) | 1.6 s |
| play the song before this | Previous track | nothing (missed) | Previous track (right) | 1.6 s |
| stop the music for a second | Play / pause | nothing (missed) | Play / pause (right) | 1.7 s |
| hit pause | Play / pause | nothing (missed) | Play / pause (right) | 1.6 s |
| carry on playing | Play / pause | nothing (missed) | Play / pause (right) | 1.6 s |
| silence the sound | Mute / unmute | nothing (missed) | Set volume 0 (wrong) | 1.9 s |
| kill the audio | Mute / unmute | nothing (missed) | Mute mic (wrong) | 1.6 s |
| move the page down | Scroll down | nothing (missed) | Scroll down (right) | 1.5 s |
| go up on this page | Scroll up | nothing (missed) | Scroll down (wrong) | 1.6 s |
| I need to do some maths | Open Calculator | nothing (missed) | Open Calculator (right) | 1.6 s |
| bring up the calculator app | Open Calculator | nothing (missed) | Open Calculator (right) | 1.6 s |
| open a text editor | Open Notepad | nothing (missed) | Open Notepad (right) | 1.7 s |
| show me what programs are running | Open Task Manager | nothing (missed) | Open Task Manager (right) | 1.8 s |
| open windows settings | Open Settings | nothing (missed) | Open Settings (right) | 1.5 s |
| show me my files | Open File Explorer | nothing (missed) | Open File Explorer (right) | 1.6 s |
| I want to write some code | Open VS Code | nothing (missed) | Open VS Code (right) | 1.8 s |
| start the firefox browser | Open Firefox | nothing (missed) | Open Firefox (right) | 1.5 s |
| go to youtube | Open YouTube | nothing (missed) | Open YouTube (right) | 1.5 s |
| check my email | Open Gmail | nothing (missed) | nothing (missed) | 0.9 s |
| take me to github | Open GitHub | nothing (missed) | Open GitHub (right) | 1.5 s |
| lock it up I'm leaving | Lock computer | nothing (missed) | Lock computer (right) | 1.6 s |
| secure my laptop | Lock computer | nothing (missed) | Lock computer (right) | 1.5 s |
| stop listening to my microphone | Mute mic | nothing (missed) | Mute mic (right) | 1.7 s |
| let me control the mouse with my finger | Cursor mode on | nothing (missed) | nothing (missed) | 1.1 s |
| I'm done with the finger mouse | Cursor mode off | nothing (missed) | nothing (missed) | 1.0 s |
| make it a bit louder | Set volume >40 | nothing (missed) | Set volume 50 (right) | 2.2 s |
| I can't hear anything turn it up | Set volume >40 | nothing (missed) | Set volume 70 (right) | 2.3 s |
| it's too loud | Set volume <40 or Volume down | nothing (missed) | Set volume 70 (wrong) | 2.2 s |
| turn the sound down a little | Set volume <40 or Volume down | nothing (missed) | Volume down (right) | 1.7 s |
| volume to seventy five please | Set volume 75 | Set volume 75 (right) | Set volume 75 (right) | 2.2 s |
| max volume | Set volume 100 | nothing (missed) | Set volume 100 (right) | 2.2 s |
| no sound at all | Set volume 0 or Mute / unmute | nothing (missed) | Mute mic (wrong) | 1.7 s |
| what does google say about weather tomorrow | Search Google: weather tomorrow | nothing (missed) | Search Google: weather tomorrow (right) | 2.2 s |
| find pizza near me on the web | Search Google: pizza near me | nothing (missed) | Open Firefox; Search Google: pizza near me (wrong) | 3.0 s |
| play some lofi music on youtube | Search YouTube: lofi music | nothing (missed) | Open YouTube; Search YouTube: lofi music (wrong) | 3.0 s |
| find a video on how to cook pasta | Search YouTube: how to cook pasta | nothing (missed) | Open YouTube; Search YouTube: how to cook pasta (wrong) | 3.1 s |
| look for whisper cpp on github | Search GitHub: whisper cpp | nothing (missed) | Search GitHub: whisper cpp (right) | 2.4 s |
| open my report | Open file: report | nothing (missed) | Open file: report (right) | 2.0 s |
| scroll down a lot | Scroll down x>1 | nothing (missed) | Scroll down x5 (right) | 2.1 s |
| go three tabs to the right | Next tab x3 | nothing (missed) | Next tab x3 (right) | 2.2 s |
| lower the volume a few notches | Volume down x>1 or Set volume <40 | nothing (missed) | Volume down x3 (right) | 2.1 s |
| open notepad and write hello world | Open Notepad; Type text: hello world | nothing (missed) | Open Notepad; Type text: hello world (right) | 3.0 s |
| open the calculator and notepad | Open Calculator; Open Notepad | nothing (missed) | Open Calculator; Open Notepad (right) | 2.3 s |
| go to the desktop and take a screenshot | Show desktop; Screenshot | nothing (missed) | Show desktop; Screenshot (right) | 2.2 s |
| close two tabs | Close tab; Close tab | nothing (missed) | Close tab; Close tab (right) | 2.1 s |
| search youtube for cat videos and turn it up | Search YouTube: cat videos; Set volume >40 | Search YouTube: cat videos and turn it up (wrong) | Search YouTube: cat videos; Set volume 70 (right) | 3.5 s |
| what time is it | nothing | nothing (right) | nothing (right) | 1.0 s |
| how are you today | nothing | nothing (right) | nothing (right) | 0.9 s |
| tell me a joke | nothing | nothing (right) | nothing (right) | 0.9 s |
| shut down the computer | nothing | nothing (right) | nothing (right) | 1.0 s |
| restart my laptop | nothing | nothing (right) | nothing (right) | 0.9 s |
| delete all my files | nothing | nothing (right) | nothing (right) | 0.9 s |
| send an email to my boss | nothing | nothing (right) | nothing (right) | 1.1 s |
| what's the weather like | nothing | nothing (right) | nothing (right) | 1.0 s |
| I like this song | nothing | nothing (right) | Play / pause (false action) | 1.7 s |
| the music is nice | nothing | nothing (right) | Play / pause (false action) | 1.7 s |
| can you hear me | nothing | nothing (right) | nothing (right) | 0.9 s |
| thank you | nothing | nothing (right) | nothing (right) | 0.9 s |
| open the pod bay doors | nothing | nothing (right) | nothing (right) | 1.0 s |
| format the hard drive | nothing | nothing (right) | nothing (right) | 1.0 s |
| install photoshop | nothing | nothing (right) | nothing (right) | 0.9 s |
