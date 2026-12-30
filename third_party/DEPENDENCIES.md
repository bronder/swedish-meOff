# Build dependencies kept out of git

| Name | Version | Licence | Source | SHA-256 (zip) |
|---|---|---|---|---|
| ONNX Runtime (win-x64 CPU) | 1.32.0 | MIT | https://github.com/microsoft/onnxruntime/releases/download/v1.32.0/onnxruntime-win-x64-1.32.0.zip | aaa1d04fcf86bd31e84b90bc0cbde80e632bd0720dcc5d8ba05c4fe45c09d127 (matches GitHub's published digest) |

Unpack into `third_party/onnxruntime/`. Only `onnxruntime.dll` ships in the app.

| OpenCV (built small from source) | 5.1.0 (the version the prototype's Python uses) | Apache-2.0 | https://github.com/opencv/opencv/archive/refs/tags/5.1.0.zip | 1de97dafda7e85aa8a3bc33774de6fab607b502ba37a34e859af1c57073f7767 (GitHub's tag zip; no published digest to compare) |

Unpack into `third_party/opencv/`, then from that folder: `cmake -S opencv-5.1.0 -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_LIST="core,imgproc,flann,features,geometry,calib" -DBUILD_SHARED_LIBS=OFF -DBUILD_opencv_world=OFF -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DOCS=OFF -DBUILD_opencv_apps=OFF -DBUILD_JAVA=OFF -DBUILD_opencv_python3=OFF -DWITH_PROTOBUF=OFF -DBUILD_PROTOBUF=OFF -DWITH_IPP=OFF -DWITH_ITT=OFF -DWITH_OPENCL=OFF -DWITH_FFMPEG=OFF -DWITH_MSMF=OFF -DWITH_DSHOW=OFF -DWITH_PNG=OFF -DWITH_JPEG=OFF -DWITH_TIFF=OFF -DWITH_WEBP=OFF -DWITH_OPENEXR=OFF -DWITH_JASPER=OFF -DWITH_OPENJPEG=OFF -DWITH_AVIF=OFF -DWITH_ADE=OFF -DCMAKE_INSTALL_PREFIX=<here>/install` then `cmake --build build --config Release --target install --parallel 8`. It is linked statically (the libraries are the `.a`-named archives under `install/x64/vc17/staticlib`), so nothing extra ships next to the app. Only ORB, the matcher and the RANSAC affine fit are used.

## Neural Amp Modeler (NAM) support

The amp can play `.nam` profiles. The engine is NeuralAmpModelerCore (MIT, https://github.com/sdatkinson/NeuralAmpModelerCore), fetched by CMake at configure time (`cmake/Nam.cmake`, pinned to commit 98e6836, version 0.7.0). It is not stored in this repository. It brings Eigen (MPL-2.0, as a submodule of the Core) and nlohmann/json (MIT). To build offline, configure with `-DFETCHCONTENT_SOURCE_DIR_NAMCORE=<path to an existing clone with its Eigen submodule>`. The Core needs C++20; only the small `ShredNam` library is built as C++20.

No profile files are bundled with the app or this repository. Profiles from TONE3000 (https://www.tone3000.com) mostly carry licences that allow use in software but not redistribution; the app loads files from the player's own disk. The checks use the small test models in the Core's `example_models` folder (made by that project for its tests), taken from the fetched copy.
