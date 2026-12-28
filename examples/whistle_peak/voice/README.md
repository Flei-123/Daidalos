# The voice of Whistle Peak

Nobody was recorded: the voice is designed from the description in `lines.json` with Qwen3-TTS
(Apache 2.0, VoiceDesign for `reference.wav`, Base to read every line with it). The words are
the captions of `../texts/*.daistr`; `<key>.sound` there names the event of each language.

    pip install qwen-tts faster-whisper soundfile
    tools/make_voice_lines.py voice/lines.json texts voice [--only voice.0]

`recordings.spoken_lines` turns the files into sound events, `kit.say` plays them.
