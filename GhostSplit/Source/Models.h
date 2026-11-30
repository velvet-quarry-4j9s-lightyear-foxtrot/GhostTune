#pragma once
// GhostSplit model files: where they live, whether they're installed, and a background downloader.
// The weights are Demucs v4 (Meta AI, MIT) exported to ONNX by demucs-onnx (MIT). They and the ONNX Runtime
// engine are downloaded once into one shared folder (not shipped inside the plugin), so the VST3 / AU / app
// don't each carry hundreds of MB.
#include <juce_core/juce_core.h>
#include <cstdlib>
#include <cstring>
#include <juce_events/juce_events.h>
#include "Separator.h"

namespace gsp
{
struct ModelInfo { const char* file; const char* label; int megabytes; bool best; const char* hfRepo; };

/** The ONNX Runtime library for this platform (downloaded next to the models). */
inline const char* runtimeFileName()
{
   #if JUCE_WINDOWS
    return "onnxruntime.dll";
   #elif JUCE_MAC
    return "libonnxruntime.dylib";
   #else
    return "libonnxruntime.so";
   #endif
}
/** ONNX Runtime version. Microsoft removed github.com/microsoft/onnxruntime (and its release downloads)
    in Nov 2026, so the engine comes from Microsoft's official NuGet package (a zip with every platform's
    library in runtimes/<rid>/native/). 1.22.0 still includes Intel Macs. GhostSplit only needs API 11 (ORT 1.11+). */
constexpr const char* kOrtVersion = "1.22.0";

/** Where to get the engine, in order: the official NuGet package, then the old GitHub archive (in case it returns). */
inline juce::StringArray runtimeArchiveUrls()
{
    const juce::String v (kOrtVersion), gh = "https://github.com/microsoft/onnxruntime/releases/download/v" + v + "/";
    juce::StringArray u { "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/" + v + "/microsoft.ml.onnxruntime." + v + ".nupkg" };
   #if JUCE_WINDOWS
    u.add (gh + "onnxruntime-win-x64-" + v + ".zip");
   #elif JUCE_MAC && (defined (__aarch64__) || defined (__arm64__))
    u.add (gh + "onnxruntime-osx-arm64-" + v + ".tgz");
   #elif JUCE_MAC
    u.add (gh + "onnxruntime-osx-x86_64-" + v + ".tgz");
   #else
    u.add (gh + "onnxruntime-linux-x64-" + v + ".tgz");
   #endif
    return u;
}
/** The library's path inside the NuGet package, then inside the GitHub archive. */
inline juce::StringArray runtimeArchiveMembers()
{
    const juce::String v (kOrtVersion);
   #if JUCE_WINDOWS
    return { "runtimes/win-x64/native/onnxruntime.dll", "lib/onnxruntime.dll" };
   #elif JUCE_MAC && (defined (__aarch64__) || defined (__arm64__))
    return { "runtimes/osx-arm64/native/libonnxruntime.dylib", "lib/libonnxruntime." + v + ".dylib" };
   #elif JUCE_MAC
    return { "runtimes/osx-x64/native/libonnxruntime.dylib", "lib/libonnxruntime." + v + ".dylib" };
   #else
    return { "runtimes/linux-x64/native/libonnxruntime.so", "lib/libonnxruntime.so." + v };
   #endif
}

/** Pulls one file out of a .zip or .tgz (gzip'd tar) archive. */
inline bool isZipFile (const juce::File& f)
{
    juce::FileInputStream in (f);
    char m[2] {};
    return in.openedOk() && in.read (m, 2) == 2 && m[0] == 'P' && m[1] == 'K';
}

inline bool extractMember (const juce::File& archive, const juce::String& memberSuffix, const juce::File& dest)
{
    if (isZipFile (archive))
    {
        juce::ZipFile zip (archive);
        for (int i = 0; i < zip.getNumEntries(); ++i)
            if (auto* e = zip.getEntry (i); e != nullptr && e->filename.replaceCharacter ('\\', '/').endsWith (memberSuffix))
            {
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
                if (in == nullptr) return false;
                dest.deleteFile();
                juce::FileOutputStream out (dest);
                return out.openedOk() && out.writeFromInputStream (*in, -1) == (juce::int64) e->uncompressedSize;
            }
        return false;
    }
    juce::FileInputStream raw (archive);
    if (! raw.openedOk()) return false;
    juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
    char hdr[512];
    for (;;)
    {
        if (gz.read (hdr, 512) != 512) return false;
        if (hdr[0] == 0) return false; // end of archive
        juce::String name (juce::CharPointer_UTF8 (hdr), juce::CharPointer_UTF8 (hdr + strnlen (hdr, 100)));
        if (memcmp (hdr + 257, "ustar", 5) == 0 && hdr[345] != 0)
            name = juce::String (juce::CharPointer_UTF8 (hdr + 345), juce::CharPointer_UTF8 (hdr + 345 + strnlen (hdr + 345, 155))) + "/" + name;
        char sz[13] {}; memcpy (sz, hdr + 124, 12);
        const juce::int64 size = std::strtoll (sz, nullptr, 8);
        const char type = hdr[156];
        const juce::int64 padded = (size + 511) / 512 * 512;
        if ((type == '0' || type == 0) && name.endsWith (memberSuffix))
        {
            dest.deleteFile();
            juce::FileOutputStream out (dest);
            if (! out.openedOk()) return false;
            juce::HeapBlock<char> buf (1 << 16);
            juce::int64 left = size;
            while (left > 0)
            {
                const int n = gz.read (buf.get(), (int) std::min<juce::int64> (left, 1 << 16));
                if (n <= 0) return false;
                out.write (buf.get(), (size_t) n);
                left -= n;
            }
            return true;
        }
        gz.skipNextBytes (padded);
    }
}


inline const std::vector<ModelInfo>& modelCatalog()
{
    static const std::vector<ModelInfo> m = {
        { "htdemucs_6s_fp16weights.onnx",        "FAST 6-stem model",  80, false, "StemSplitio/htdemucs-6s-onnx" },
        { "htdemucs_ft_drums_fp16weights.onnx",  "BEST drums model",  160, true,  "StemSplitio/htdemucs-ft-drums-onnx" },
        { "htdemucs_ft_bass_fp16weights.onnx",   "BEST bass model",   160, true,  "StemSplitio/htdemucs-ft-bass-onnx" },
        { "htdemucs_ft_other_fp16weights.onnx",  "BEST other model",  160, true,  "StemSplitio/htdemucs-ft-other-onnx" },
        { "htdemucs_ft_vocals_fp16weights.onnx", "BEST vocals model", 160, true,  "StemSplitio/htdemucs-ft-vocals-onnx" },
    };
    return m;
}

inline juce::File modelDir()
{
    if (auto env = juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_MODELS", {}); env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ptwn.ghst").getChildFile ("GhostSplit").getChildFile ("Models");
}

inline juce::File runtimeFile()
{
    if (auto env = juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_ORT", {}); env.isNotEmpty()) return juce::File (env);
    return modelDir().getChildFile (runtimeFileName());
}
inline bool runtimeInstalled() { return runtimeFile().existsAsFile() && runtimeFile().getSize() > 1024 * 1024; }

/** Unpacks this platform's engine library from a NuGet package or a release archive. */
inline bool extractRuntime (const juce::File& archive)
{
    for (auto& m : runtimeArchiveMembers())
        if (extractMember (archive, m, runtimeFile())) return true;
    return false;
}

/** A model counts as installed if it exists and looks like an ONNX protobuf. (Downloads land as .part files and
    are only renamed once the full length arrived, so a half-finished download never looks installed.) */
inline bool modelInstalled (const ModelInfo& m)
{
    const auto f = modelDir().getChildFile (m.file);
    if (! f.existsAsFile() || f.getSize() < 64) return false;
    juce::FileInputStream in (f);
    return in.openedOk() && in.readByte() == 0x08; // ONNX ModelProto starts with field 1 (ir_version), varint
}

inline ModelPaths modelPaths()
{
    ModelPaths p;
    const auto d = modelDir();
    p.runtime = runtimeFile();
    p.sixStem = d.getChildFile (modelCatalog()[0].file);
    p.ft = { d.getChildFile (modelCatalog()[1].file), d.getChildFile (modelCatalog()[2].file), d.getChildFile (modelCatalog()[3].file), d.getChildFile (modelCatalog()[4].file) };
    return p;
}

inline bool fastReady() { return runtimeInstalled() && modelInstalled (modelCatalog()[0]); }
inline bool bestReady (int stems)
{
    if (! runtimeInstalled()) return false;
    for (int i = 1; i < 5; ++i) if (! modelInstalled (modelCatalog()[(size_t) i])) return false;
    return stems == 4 || modelInstalled (modelCatalog()[0]);
}
inline int downloadMegabytes (bool best)
{
    int mb = runtimeInstalled() ? 0 : 40;
    for (auto& m : modelCatalog()) if ((! m.best || best) && ! modelInstalled (m)) mb += m.megabytes;
    return mb;
}

/** Downloads missing models in the background. Poll progress() / status() from the UI. */
class ModelDownloader : private juce::Thread
{
public:
    ModelDownloader() : juce::Thread ("GhostSplit model download") {}
    ~ModelDownloader() override { stopThread (8000); }

    void start (bool includeBest)
    {
        if (isThreadRunning()) return;
        wantBest = includeBest;
        failed = false;
        startThread (juce::Thread::Priority::low);
    }
    void cancel() { signalThreadShouldExit(); }
    bool busy() const { return isThreadRunning(); }
    float progress() const { return prog.load(); }
    juce::String status() const { const juce::ScopedLock l (lock); return statusText; }
    bool hasFailed() const { return failed.load(); }

    /** Copies any model files found in a folder the user picked (manual install). Returns how many. */
    static int importFrom (const juce::File& folder)
    {
        int n = 0;
        modelDir().createDirectory();
        for (auto& m : modelCatalog())
        {
            auto src = folder.getChildFile (m.file);
            if (! src.existsAsFile()) { auto found = folder.findChildFiles (juce::File::findFiles, true, m.file); if (! found.isEmpty()) src = found[0]; }
            if (src.existsAsFile() && src.copyFileTo (modelDir().getChildFile (m.file))) ++n;
        }
        {   // the engine: either the library itself or the official release archive
            auto found = folder.findChildFiles (juce::File::findFiles, true, juce::String (runtimeFileName()) + ";" + runtimeArchiveMembers()[1].fromLastOccurrenceOf ("/", false, false));
            if (! found.isEmpty() && found[0].copyFileTo (runtimeFile())) ++n;
            else
            {
                auto archives = folder.findChildFiles (juce::File::findFiles, false, "*onnxruntime*.nupkg;onnxruntime-*.tgz;onnxruntime-*.zip");
                if (! archives.isEmpty() && extractRuntime (archives[0])) ++n;
            }
        }
        return n;
    }

private:
    void setStatus (const juce::String& s) { const juce::ScopedLock l (lock); statusText = s; }

    void run() override
    {
        modelDir().createDirectory();
        std::vector<ModelInfo> todo;
        if (! runtimeInstalled()) todo.push_back ({ runtimeFileName(), "AI engine (ONNX Runtime)", 40, false, nullptr });
        for (auto& m : modelCatalog()) if ((! m.best || wantBest) && ! modelInstalled (m)) todo.push_back (m);
        juce::int64 total = 0, done = 0;
        for (auto& m : todo) total += (juce::int64) m.megabytes * 1024 * 1024;
        prog.store (todo.empty() ? 1.0f : 0.0f);
        for (auto& m : todo)
        {
            bool ok = false;
            juce::StringArray urls;
            if (m.hfRepo == nullptr) urls = runtimeArchiveUrls();
            else urls.add (juce::String ("https://huggingface.co/") + m.hfRepo + "/resolve/main/" + m.file);
            for (auto& url : urls)
            {
                if (threadShouldExit()) { setStatus ("Download cancelled."); return; }
                ok = fetch (url, m, done, total);
                if (ok) break;
            }
            if (! ok)
            {
                failed = true;
                setStatus (juce::String ("Couldn't download ") + m.label + ". Check your internet, or use IMPORT (see INSTALL.txt for where to get the files).");
                return;
            }
            done += (juce::int64) m.megabytes * 1024 * 1024;
        }
        prog.store (1.0f);
        setStatus ("Models ready.");
    }

    bool fetch (const juce::String& url, const ModelInfo& m, juce::int64 doneBefore, juce::int64 total)
    {
        setStatus (juce::String ("Downloading ") + m.label + " (" + juce::String (m.megabytes) + " MB)...");
        int status = 0;
        juce::StringPairArray headers;
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (10).withStatusCode (&status).withResponseHeaders (&headers);
        auto in = juce::URL (url).createInputStream (opts);
        if (in == nullptr || status >= 400) return false;
        const auto dest = modelDir().getChildFile (m.file);
        const bool isRuntime = m.hfRepo == nullptr;
        const auto tmp = isRuntime ? modelDir().getChildFile (url.fromLastOccurrenceOf ("/", false, false) + ".part")
                                   : dest.withFileExtension (".part");
        tmp.deleteFile();
        {
            juce::FileOutputStream out (tmp);
            if (! out.openedOk()) return false;
            juce::HeapBlock<char> buf (1 << 20);
            juce::int64 got = 0;
            for (;;)
            {
                if (threadShouldExit()) return false;
                const int n = in->read (buf.get(), 1 << 20);
                if (n <= 0) break;
                if (! out.write (buf.get(), (size_t) n)) return false;
                got += n;
                prog.store ((float) juce::jlimit (0.0, 1.0, (double) (doneBefore + got) / (double) juce::jmax ((juce::int64) 1, total)));
            }
            out.flush();
            const auto expected = in->getTotalLength();
            if (expected > 0 && got != expected) return false;
        }
        if (isRuntime)
        {
            setStatus ("Unpacking the AI engine...");
            const auto archive = tmp.withFileExtension ("archive");
            archive.deleteFile();
            tmp.moveFileTo (archive);
            const bool ok = extractRuntime (archive);
            archive.deleteFile();
            if (! ok || ! runtimeInstalled()) { runtimeFile().deleteFile(); return false; }
            return true;
        }
        dest.deleteFile();
        if (! tmp.moveFileTo (dest)) return false;
        const bool ok = modelInstalled (m);
        if (! ok) { dest.deleteFile(); return false; }
        return true;
    }

    juce::CriticalSection lock;
    juce::String statusText;
    std::atomic<float> prog { 0 };
    std::atomic<bool> failed { false };
    bool wantBest = false;
};
} // namespace gsp
