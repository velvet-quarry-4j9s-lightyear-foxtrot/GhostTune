#include "Separator.h"
#include "OrtMin.h"
#include <mutex>
#include <thread>

namespace gsp
{
namespace
{
struct Cancelled {};

/** The ONNX Runtime library, loaded once per process and never unloaded (its thread pools don't like it). */
struct Runtime
{
    const ort::Api* api = nullptr;
    ort::OrtEnv* env = nullptr;
    juce::String version, loadedFrom;

    static Runtime& get (const juce::File& lib)
    {
        static std::mutex m;
        static std::unique_ptr<Runtime> rt;
        std::lock_guard<std::mutex> l (m);
        if (rt == nullptr || rt->api == nullptr) { rt = std::make_unique<Runtime>(); rt->load (lib); }
        return *rt;
    }

    void load (const juce::File& lib)
    {
        if (! lib.existsAsFile()) return;
        auto* dl = new juce::DynamicLibrary(); // intentionally leaked: never unload the runtime
        if (! dl->open (lib.getFullPathName())) return;
        auto getBase = (ort::GetApiBaseFn) dl->getFunction ("OrtGetApiBase");
        if (getBase == nullptr) return;
        const auto* base = getBase();
        if (base == nullptr) return;
        api = base->GetApi (ort::kApiVersion);
        if (api == nullptr) return;
        version = base->GetVersionString();
        loadedFrom = lib.getFullPathName();
        if (auto* st = api->CreateEnv (ort::LoggingError, "GhostSplit", &env)) { api->ReleaseStatus (st); api = nullptr; }
    }

    void check (ort::OrtStatus* st) const
    {
        if (st == nullptr) return;
        std::string msg = api->GetErrorMessage (st);
        api->ReleaseStatus (st);
        throw std::runtime_error (msg);
    }
};

/** RAII wrappers over the handful of ORT objects we use. */
struct Session
{
    Runtime& rt;
    ort::OrtSession* s = nullptr;
    std::string inName, outName;
    int64_t segment = 343980; // samples per run (7.8 s at 44.1 kHz), read from the model

    Session (Runtime& r, const juce::File& model, int threads) : rt (r)
    {
        ort::OrtSessionOptions* so = nullptr;
        rt.check (rt.api->CreateSessionOptions (&so));
        struct SoGuard { const ort::Api* a; ort::OrtSessionOptions* p; ~SoGuard() { a->ReleaseSessionOptions (p); } } g { rt.api, so };
        rt.check (rt.api->SetIntraOpNumThreads (so, threads));
        rt.check (rt.api->SetInterOpNumThreads (so, 1));
        rt.check (rt.api->SetSessionExecutionMode (so, ort::ExecSequential));
        rt.check (rt.api->SetSessionGraphOptimizationLevel (so, ort::GraphOptAll));
       #if defined (_WIN32)
        rt.check (rt.api->CreateSession (rt.env, model.getFullPathName().toWideCharPointer(), so, &s));
       #else
        rt.check (rt.api->CreateSession (rt.env, model.getFullPathName().toRawUTF8(), so, &s));
       #endif
        ort::OrtAllocator* alloc = nullptr;
        rt.check (rt.api->GetAllocatorWithDefaultOptions (&alloc));
        char* name = nullptr;
        rt.check (rt.api->SessionGetInputName (s, 0, alloc, &name)); inName = name; rt.check (rt.api->AllocatorFree (alloc, name));
        rt.check (rt.api->SessionGetOutputName (s, 0, alloc, &name)); outName = name; rt.check (rt.api->AllocatorFree (alloc, name));
        // fixed segment length baked into the exported graph: input shape (1, 2, N)
        ort::OrtTypeInfo* ti = nullptr;
        rt.check (rt.api->SessionGetInputTypeInfo (s, 0, &ti));
        const ort::OrtTensorTypeAndShapeInfo* tsi = nullptr;
        rt.check (rt.api->CastTypeInfoToTensorInfo (ti, &tsi));
        size_t nd = 0; rt.check (rt.api->GetDimensionsCount (tsi, &nd));
        if (nd == 3) { int64_t d[3] {}; rt.check (rt.api->GetDimensions (tsi, d, 3)); if (d[2] > 0) segment = d[2]; }
        rt.api->ReleaseTypeInfo (ti);
    }
    ~Session() { if (s != nullptr) rt.api->ReleaseSession (s); }

    /** One forward pass: x is (2, segment) interleaved by channel. Returns (S, 2, segment) as a flat vector. */
    std::vector<float> run (std::vector<float>& x, int& numStems, const std::atomic<bool>& cancel)
    {
        ort::OrtMemoryInfo* mem = nullptr;
        rt.check (rt.api->CreateCpuMemoryInfo (ort::ArenaAllocator, ort::MemTypeDefault, &mem));
        const int64_t shape[3] = { 1, 2, segment };
        ort::OrtValue* in = nullptr;
        auto st = rt.api->CreateTensorWithDataAsOrtValue (mem, x.data(), x.size() * sizeof (float), shape, 3, ort::ElementFloat, &in);
        rt.api->ReleaseMemoryInfo (mem);
        rt.check (st);
        ort::OrtRunOptions* ro = nullptr;
        rt.check (rt.api->CreateRunOptions (&ro));
        // a watcher stops the run mid-way if the user hits CANCEL
        std::atomic<bool> finished { false };
        std::thread watcher ([&] { while (! finished.load()) { if (cancel.load()) { rt.api->RunOptionsSetTerminate (ro); return; } std::this_thread::sleep_for (std::chrono::milliseconds (40)); } });
        const char* inNames[] = { inName.c_str() };
        const char* outNames[] = { outName.c_str() };
        ort::OrtValue* out = nullptr;
        const ort::OrtValue* inputs[] = { in };
        auto runSt = rt.api->Run (s, ro, inNames, inputs, 1, outNames, 1, &out);
        finished.store (true);
        watcher.join();
        rt.api->ReleaseRunOptions (ro);
        rt.api->ReleaseValue (in);
        if (cancel.load()) { if (runSt) rt.api->ReleaseStatus (runSt); if (out) rt.api->ReleaseValue (out); throw Cancelled {}; }
        rt.check (runSt);
        ort::OrtTensorTypeAndShapeInfo* info = nullptr;
        rt.check (rt.api->GetTensorTypeAndShape (out, &info));
        size_t nd = 0; rt.check (rt.api->GetDimensionsCount (info, &nd));
        std::vector<int64_t> dims (nd);
        rt.check (rt.api->GetDimensions (info, dims.data(), nd));
        rt.api->ReleaseTensorTypeAndShapeInfo (info);
        if (nd != 4 || dims[2] != 2 || dims[3] != segment) { rt.api->ReleaseValue (out); throw std::runtime_error ("Unexpected model output shape"); }
        numStems = (int) dims[1];
        void* data = nullptr;
        rt.check (rt.api->GetTensorMutableData (out, &data));
        std::vector<float> res ((const float*) data, (const float*) data + (size_t) numStems * 2 * (size_t) segment);
        rt.api->ReleaseValue (out);
        return res;
    }
};
} // namespace

int Separator::defaultThreads()
{
    const int hw = (int) std::thread::hardware_concurrency();
    return juce::jlimit (1, 16, hw > 2 ? hw - 1 : 1); // leave a core for FL
}

juce::String Separator::runtimeVersion (const juce::File& runtime)
{
    auto& rt = Runtime::get (runtime);
    return rt.api != nullptr ? rt.version : juce::String();
}

std::vector<Buf> Separator::runOnnx (const juce::File& runtime, const juce::File& model, const Buf& mix, int threads,
                                     const std::atomic<bool>& cancel, const std::function<void (float)>& progress)
{
    auto& rt = Runtime::get (runtime);
    if (rt.api == nullptr) throw std::runtime_error ("The AI engine (ONNX Runtime) isn't installed or couldn't load. Click DOWNLOAD.");
    if (! model.existsAsFile()) throw std::runtime_error (("Model file missing: " + model.getFileName()).toStdString());
    Session sess (rt, model, juce::jlimit (1, 16, threads <= 0 ? defaultThreads() : threads));

    const int N = mix.getNumSamples();
    const int L = (int) sess.segment, overlap = L / 4, stride = L - overlap;
    const int chunks = juce::jmax (1, (N - overlap + stride - 1) / stride);
    std::vector<Buf> out;
    std::vector<float> wsum ((size_t) N, 0.0f), x ((size_t) 2 * L);
    int S = 0;
    for (int c = 0; c < chunks; ++c)
    {
        if (cancel.load()) throw Cancelled {};
        const int start = c * stride, len = std::min (L, N - start);
        std::fill (x.begin(), x.end(), 0.0f);
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* src = mix.getReadPointer (juce::jmin (ch, mix.getNumChannels() - 1));
            std::copy (src + start, src + start + len, x.begin() + (ptrdiff_t) ch * L);
        }
        int stems = 0;
        auto y = sess.run (x, stems, cancel);
        if (out.empty()) { S = stems; out.resize ((size_t) S); for (auto& b : out) { b.setSize (2, N); b.clear(); } }
        // triangular crossfade where chunks overlap (none at the very start / end)
        for (int i = 0; i < len; ++i)
        {
            float w = 1.0f;
            if (c > 0 && i < overlap) w = (float) (i + 1) / (float) (overlap + 1);
            if (c < chunks - 1 && i >= L - overlap) w = std::min (w, (float) (L - i) / (float) (overlap + 1));
            wsum[(size_t) (start + i)] += w;
            for (int s = 0; s < S; ++s)
                for (int ch = 0; ch < 2; ++ch)
                    out[(size_t) s].getWritePointer (ch)[start + i] += w * y[((size_t) s * 2 + (size_t) ch) * (size_t) L + (size_t) i];
        }
        if (progress) progress ((float) (c + 1) / (float) chunks);
    }
    for (auto& b : out)
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = b.getWritePointer (ch);
            for (int i = 0; i < N; ++i) d[i] /= std::max (1e-6f, wsum[(size_t) i]);
        }
    return out;
}

juce::String Separator::run (const Buf& mixIn, const SplitRequest& req, const ModelPaths& models, const std::atomic<bool>& cancel,
                             Progress progress, std::array<Buf, kStems>& out, std::array<bool, kStems>& produced)
{
    produced.fill (false);
    Buf mix (2, mixIn.getNumSamples());
    for (int ch = 0; ch < 2; ++ch) mix.copyFrom (ch, 0, mixIn, juce::jmin (ch, mixIn.getNumChannels() - 1), 0, mixIn.getNumSamples());
    const int threads = juce::jlimit (1, 16, req.threads <= 0 ? defaultThreads() : req.threads);

    struct Pass { juce::File file; juce::String label; int ftIndex; };
    std::vector<Pass> passes;
    const bool six = req.stems == 6;
    if (req.best)
    {
        static const char* ftNames[] = { "drums", "bass", "other", "vocals" };
        for (int i : { 3, 0, 1, 2 }) passes.push_back ({ models.ft[(size_t) i], juce::String ("BEST ") + ftNames[i] + " model", i });
        if (six) passes.push_back ({ models.sixStem, "Guitar + piano model", -1 });
    }
    else passes.push_back ({ models.sixStem, "FAST model", -1 });

    try
    {
        std::array<Buf, kStems> res;
        for (size_t p = 0; p < passes.size(); ++p)
        {
            const auto& pass = passes[p];
            const float base = (float) p / (float) passes.size(), span = 1.0f / (float) passes.size();
            if (progress) progress (base * 0.94f, "Loading the " + pass.label + "...");
            auto stems = runOnnx (models.runtime, pass.file, mix, threads, cancel,
                                  [&] (float f) { if (progress) progress ((base + span * f) * 0.94f, pass.label + " (" + juce::String (threads) + " cores)"); });
            if (stems.size() < 4) throw std::runtime_error ("The model returned too few stems");
            // Demucs source order: drums, bass, other, vocals, [guitar, piano]
            auto take = [&] (StemId id, int src) { if (src < (int) stems.size()) { res[(size_t) id] = std::move (stems[(size_t) src]); produced[(size_t) id] = true; } };
            if (pass.ftIndex >= 0) { static const StemId map[] = { Drums, Bass, Other, Vocals }; take (map[pass.ftIndex], pass.ftIndex); }
            else if (req.best) { take (Guitar, 4); take (Piano, 5); take (Other, 2); }   // vocals / drums / bass come from the specialists
            else { take (Drums, 0); take (Bass, 1); take (Other, 2); take (Vocals, 3); take (Guitar, 4); take (Piano, 5); }
        }
        if (! six)
        {
            for (auto id : { Guitar, Piano })
                if (produced[(size_t) id])
                {
                    for (int ch = 0; ch < 2; ++ch) res[Other].addFrom (ch, 0, res[(size_t) id], ch, 0, mix.getNumSamples());
                    produced[(size_t) id] = false;
                }
        }
        if (progress) progress (0.95f, "Cleaning up the stems...");
        std::vector<Buf*> list;
        for (int s = 0; s < kStems; ++s) if (produced[(size_t) s]) list.push_back (&res[(size_t) s]);
        refine (mix, list, req.sumToMix, req.cleanup, &cancel);
        if (cancel.load()) throw Cancelled {};
        for (int s = 0; s < kStems; ++s) if (produced[(size_t) s]) out[(size_t) s] = std::move (res[(size_t) s]);
        if (progress) progress (1.0f, "Done");
        return {};
    }
    catch (const Cancelled&) { produced.fill (false); return "Cancelled"; }
    catch (const std::bad_alloc&) { produced.fill (false); return "Ran out of memory. Try FAST mode or a shorter file."; }
    catch (const std::exception& e) { produced.fill (false); return juce::String (e.what()); }
}

void Separator::refine (const Buf& mix, std::vector<Buf*> stems, bool sumToMix, float cleanup, const std::atomic<bool>* cancel)
{
    if (stems.empty() || (! sumToMix && cleanup <= 0.001f)) return;
    const int N = mix.getNumSamples(), S = (int) stems.size();
    Stft st (12);
    const float c = juce::jlimit (0.0f, 1.0f, cleanup);
    const double p = 2.0 + 6.0 * c; // sharper masks = less bleed (and more "watery" artifacts)
    std::vector<float> mag ((size_t) S);
    for (int ch = 0; ch < 2; ++ch)
    {
        if (cancel != nullptr && cancel->load()) return;
        std::vector<Cpx> M;
        st.forward (mix.getReadPointer (ch), N, M);
        std::vector<std::vector<Cpx>> X ((size_t) S);
        for (int s = 0; s < S; ++s) st.forward (stems[(size_t) s]->getReadPointer (ch), N, X[(size_t) s]);
        for (size_t i = 0; i < M.size(); ++i)
        {
            Cpx sum {};
            double tot = 0, totP = 0;
            for (int s = 0; s < S; ++s)
            {
                sum += X[(size_t) s][i];
                mag[(size_t) s] = std::abs (X[(size_t) s][i]);
                tot += (double) mag[(size_t) s] * mag[(size_t) s];
                totP += std::pow ((double) mag[(size_t) s] + 1e-12, p);
            }
            const Cpx resid = M[i] - sum;
            for (int s = 0; s < S; ++s)
            {
                // share the residual out by energy: the stems now add up to the mix exactly
                const float wRes = tot > 0 ? (float) (mag[(size_t) s] * mag[(size_t) s] / tot) : 1.0f / (float) S;
                Cpx v = X[(size_t) s][i] + resid * wRes;
                if (c > 0)
                {
                    const float sharp = (float) (std::pow ((double) mag[(size_t) s] + 1e-12, p) / totP);
                    v = (1.0f - c) * v + c * (M[i] * sharp); // both terms sum to the mix
                }
                X[(size_t) s][i] = v;
            }
        }
        for (int s = 0; s < S; ++s) st.inverse (X[(size_t) s], N, stems[(size_t) s]->getWritePointer (ch));
    }
}
} // namespace gsp
