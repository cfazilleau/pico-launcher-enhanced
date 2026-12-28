#pragma once

class DSPicoUsbOutEndpoint
{
public:
    explicit DSPicoUsbOutEndpoint(u8 endpointAddress)
        : _endpointAddress(endpointAddress), _currentDSPicoBuffer(0), _buffer(nullptr)
        , _bufferLength(0), _bufferOffset(0), _totalReceived(0), _transferActive(false)
    {
        rtos_createMutex(&_mutex);
    }

    void BeginTransfer(u8* buffer, u32 length);
    void ProcessTransferCompleteEvent(u32 transferredBytes);

    /// @brief Forgets a transfer that a bus reset or a new setup packet has cut off.
    ///        (Changed for Pico Launcher Enhanced, not in the original.)
    void AbortTransfer();
private:
    u8 _endpointAddress;
    u8 _currentDSPicoBuffer;
    u8* _buffer;
    u32 _bufferLength;
    u32 _bufferOffset;
    u32 _totalReceived;
    bool _transferActive;
    rtos_mutex_t _mutex;

    void ReceiveUsbBlock();
};
