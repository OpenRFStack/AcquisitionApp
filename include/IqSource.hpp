/*
========================================================================
Project: OpenRFStack
Author:  Brendan Michaud
Year:    2026
Part of OpenRFStack (https://github.com/OpenRFStack)

Licensed under the Personal Use License.
Do not use for commercial, organizational, or military purposes.
Contact author for permission: https://github.com/OpenRFStack
========================================================================
*/
#pragma once
/**
 * @file IqSource.hpp
 * @brief Abstract IQ dwell source interface.
 *
 * SpectrumScanner calls IqSource::next() in a loop to obtain successive dwells.
 * Two implementations exist:
 * - **TaskManagerIqSource** (production) — submits SCAN tasks via AMQP and
 *   receives CF32 IQ packets over UDP from SdrResourceManager.
 * - **SoapyIqSource** (unit tests only) — drives a SoapySDR device directly,
 *   bypassing AMQP entirely.
 */
#include <atomic>
#include <chrono>
#include <complex>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <au/units/hertz.hh>

namespace acq
{

/**
 * @brief One dwell's worth of IQ data from a single frequency position.
 *
 * ch_samples[c] holds all samples for channel @p c.
 * For a single-channel PlutoSDR, ch_samples has one element.
 */
struct Dwell
{
    au::QuantityD<au::Hertz> center_hz{au::hertz(0.0)};  ///< LO centre frequency for this dwell.
    /// Sample rate of the delivered samples (packet header, ICD §10.1).
    /// 0 = unknown (sources without a header) — consumers fall back to the
    /// configured rate.
    double sample_rate_hz = 0.0;
    /// Samples per channel: ch_samples[channel][sample_index].
    /// Each sample is a CF32 complex<float> (I + jQ).
    std::vector<std::vector<std::complex<float>>> ch_samples;
};

/// The controller refused the request (radio busy, constraints): expected
/// under contention, unlike a timeout or a broken connection (ACQ-36).
struct SourceRejected : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

/**
 * @brief Abstract source of IQ dwells consumed by SpectrumScanner.
 *
 * Non-copyable. Implementations must be thread-safe with respect to stop()
 * being called from a different thread than next().
 */
class IqSource
{
public:
    virtual ~IqSource()                  = default;
    IqSource(const IqSource&)            = delete;
    IqSource& operator=(const IqSource&) = delete;

    /**
     * @brief Connect to the source (open device or submit task).
     * @throws SourceRejected if the controller refused the request,
     *         std::runtime_error on other failures.
     */
    virtual void open() = 0;

    /// Back off @p ms after a failed open(), returning early while @p run
    /// stays true only if the source learns the radio may be free (ACQ-39).
    virtual void waitRetry(int ms, const std::atomic<bool>& run)
    {
        for (int waited = 0; waited < ms && run.load(); waited += 100)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    /// @brief Release all resources and cancel any in-flight task.
    virtual void close() = 0;

    /**
     * @brief Signal stop from another thread.
     *
     * After stop() is called, the next call to next() will return false
     * as soon as the current dwell completes.  Thread-safe.
     */
    virtual void stop() = 0;

    /**
     * @brief Block until the next dwell is ready.
     *
     * Fills @p d.center_hz and @p d.ch_samples on success.
     *
     * @param d  Output dwell (overwritten on return).
     * @return   true if a dwell was delivered; false if stopped or exhausted.
     */
    virtual bool next(Dwell& d) = 0;

    /// @brief Number of RX channels this source delivers per dwell.
    virtual int numChannels() const = 0;

protected:
    IqSource() = default;
};

}  // namespace acq

/*
========================================================================
End of file — OpenRFStack
Subject to Personal Use License
https://github.com/OpenRFStack
========================================================================
*/
