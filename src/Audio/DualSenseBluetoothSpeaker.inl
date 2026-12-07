class DualSenseBluetoothSpeaker {
public:
    static constexpr int SampleRate = 45000;
    static constexpr auto Period = std::chrono::nanoseconds(21333333);
    using Report = DualSenseBluetoothReport;

    ~DualSenseBluetoothSpeaker() {
        if (encoder) destroy(encoder);
        if (library) FreeLibrary(library);
        if (event) CloseHandle(event);
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }

    bool Open() {
        USHORT reportLength = 0;
        handle = EngineInput::DualSenseController::Get().DuplicateBluetoothSpeakerHandle(reportLength);
        if (handle == INVALID_HANDLE_VALUE || reportLength > 1024) return false;
        writeLength = (std::max)(static_cast<DWORD>(Report::Bytes), static_cast<DWORD>(reportLength));
        event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event) return false;

        wchar_t executable[32768]{};
        const DWORD size = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
        if (!size || size >= std::size(executable)) return false;
        const auto path = std::filesystem::path(executable).parent_path() / L"ThirdParty/Xiph/Opus/opus.dll";
        library = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) return false;
        const auto create = reinterpret_cast<void* (__cdecl*)(int, int, int, int*)>(GetProcAddress(library, "opus_encoder_create"));
        const auto control = reinterpret_cast<int (__cdecl*)(void*, int, ...)>(GetProcAddress(library, "opus_encoder_ctl"));
        encode = reinterpret_cast<int (__cdecl*)(void*, const float*, int, unsigned char*, int)>(GetProcAddress(library, "opus_encode_float"));
        destroy = reinterpret_cast<void (__cdecl*)(void*)>(GetProcAddress(library, "opus_encoder_destroy"));
        if (!create || !control || !encode || !destroy) return false;
        constexpr int applicationAudio = 2049;
        constexpr int setBitrate = 4002, setComplexity = 4010, setVbr = 4006;
        int error = 0;
        encoder = create(48000, 2, applicationAudio, &error);
        return encoder && error == 0 && control(encoder, setBitrate, 160000) == 0 &&
            control(encoder, setVbr, 0) == 0 && control(encoder, setComplexity, 0) == 0;
    }

    bool Write(const float* samples) {
        counter = static_cast<uint8_t>(counter + 2);
        auto packet = Report::Begin(sequence++, counter);
        for (int i = 0; i < 2; ++i) {
            const int bytes = encode(encoder, samples + i * Report::FramesPerPacket * 2, Report::FramesPerPacket,
                packet.data() + Report::AudioOffset + i * Report::BytesPerPacket, Report::BytesPerPacket);
            if (bytes != Report::BytesPerPacket) return false;
        }
        Report::Finish(packet);
        auto outputLock = EngineInput::DualSenseController::Get().LockHidOutput();
        std::array<uint8_t, 1024> output{};
        std::copy(packet.begin(), packet.end(), output.begin());
        OVERLAPPED operation{};
        operation.hEvent = event;
        ResetEvent(event);
        DWORD written = 0;
        if (WriteFile(handle, output.data(), writeLength, &written, &operation)) return written >= Report::Bytes;
        if (GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(event, 25) == WAIT_OBJECT_0)
            return GetOverlappedResult(handle, &operation, &written, FALSE) && written >= Report::Bytes;
        CancelIoEx(handle, &operation);
        GetOverlappedResult(handle, &operation, &written, TRUE);
        return false;
    }

private:
    HANDLE handle = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    HMODULE library = nullptr;
    void* encoder = nullptr;
    int (__cdecl* encode)(void*, const float*, int, unsigned char*, int) = nullptr;
    void (__cdecl* destroy)(void*) = nullptr;
    DWORD writeLength = 0;
    uint8_t sequence = 0, counter = 0;
};
