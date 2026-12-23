PC test for the clip decoder, resampler and alarm schedule that ship in the sketch.
  sh sync_core.sh                       copies the clip core out of the sketch into clipcore.h
  ffmpeg ... (see test_clips.cpp for the file names: t44.wav, t8s.wav, t22m.wav, tone.mp3, tone_id3.mp3, t_adpcm.wav)
  g++ -O1 -fsanitize=address,undefined -o t test_clips.cpp && ASAN_OPTIONS=detect_leaks=0 ./t
