# scene_shot - what a project's scene costs on a real GPU

One picture from a fixed camera, median GPU and frame time. The agent tool does
the same with `render.shot` and `dai perf`, but only on Linux; this is one file
to carry to a Windows machine next to the project folder.

```sh
./build_win.sh && tools/build_runtime.sh windows      # build-win/scene_shot.exe
scene_shot.exe project scenes/interior.daidalos out.png --eye 2.25,1.45,1.95 --target -1.6,0.85,-1.2 --fov 62 --effects "quality=high"
```

`-` instead of a file name measures without writing a picture. The cameras of the
comparison scenes are in `examples/graphics_target/interior.py` and `street.py`.
