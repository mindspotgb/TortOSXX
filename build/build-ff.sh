set -e
# FFmpeg 6.1.2, unmodified: the release is https://ffmpeg.org/releases/ffmpeg-6.1.2.tar.xz
# (sha256 3b624649725ecdc565c903ca6643d41f33bd49239922e45c9b1442c63dca4e38);
# the same source is the n6.1.2 tag of https://github.com/FFmpeg/FFmpeg
# (b1a4534186ca51b0457579fc05a5739eb2cc45cd). Either, unpacked into /dl/ffmpeg-6.1.2.
rm -rf /w/ffmpeg && mkdir -p /w && cp -a /dl/ffmpeg-6.1.2 /w/ffmpeg && cd /w/ffmpeg
rm -rf .git
[ -f VERSION ] || echo 6.1.2 > VERSION
./configure --prefix=/ff/out --enable-cross-compile --arch=aarch64 --target-os=linux \
 --cross-prefix=aarch64-linux-gnu- --cpu=cortex-a53 --enable-shared --disable-static \
 --disable-programs --disable-doc --disable-everything --disable-network --disable-avdevice --disable-swscale --disable-postproc \
 --disable-autodetect --enable-swresample --enable-avfilter \
 --enable-protocol=file --enable-demuxer=mp3,flac,ogg,wav,mov,matroska,aac,aiff,ape,wv,asf,dsf \
 --enable-parser=mpegaudio,flac,aac,vorbis,opus \
 --enable-decoder=mp3,mp3float,flac,vorbis,opus,aac,aac_latm,alac,ape,wavpack,wmav1,wmav2,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_f32le,pcm_u8,mjpeg,png \
 --enable-filter=abuffer,abuffersink,volume,aresample,aformat,atempo,anull >/tmp/cfg.log 2>&1 || { tail -20 /tmp/cfg.log; exit 1; }
grep -q 'License: LGPL version 2.1 or later' ffbuild/config.log 2>/dev/null || grep -q 'CONFIG_GPL 0' config.h || { echo "ffmpeg: not an LGPL configuration"; exit 1; }
make -j"$(nproc)" >/tmp/mk-ff.log 2>&1 || { tail -20 /tmp/mk-ff.log; exit 1; }
make install >/dev/null
for l in libavcodec.so.60 libavfilter.so.9 libavformat.so.60 libavutil.so.58 libswresample.so.4; do
	cp -L /ff/out/lib/$l /out/lib/$l
done
