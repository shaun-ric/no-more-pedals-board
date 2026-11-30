#include "AudioEngine.h"

#include <cmath>

void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const double sr = device->getCurrentSampleRate();
    const int bs = device->getCurrentBufferSizeSamples();
    bufferCapacity = juce::jmax (bs * 2, 2048);
    sampleRate = sr;

    rig.graph().prepare (sr, bufferCapacity);

    // The outputs start silent and fade in over 20 ms, so a device that comes back (after a USB dropout,
    // say) or a change of device settings never starts with a thump.
    safety.reset (sr, 0.02);
    safety.setCurrentAndTargetValue (0.0f);

    loopCounter = 0;
    sinceFire = -1;
    lastCallbackTicks = 0;   // the first callback after a (re)start is not late
    resetStats();
}

void AudioEngine::resetStats()
{
    rig.graph().resetTimings();
    blocks = 0;
    overruns = 0;
    lateCallbacks = 0;
    maxGapNs = 0;
    sumNs = 0;
    maxNs = 0;
    loopLast = 0;
    loopMin = INT_MAX;
    loopMax = 0;
    loopCount = 0;
    loopSum = 0;
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                    float* const* outputChannelData, int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();

    for (int c = 0; c < numOutputChannels; ++c)
        if (outputChannelData[c] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[c], numSamples);

    const double sr = sampleRate.load();

    // Time since the previous callback (two atomics, no locks).
    if (lastCallbackTicks != 0 && sr > 0.0)
    {
        const auto gapNs = (uint64_t) (juce::Time::highResolutionTicksToSeconds (startTicks - lastCallbackTicks) * 1.0e9);
        if (gapNs > maxGapNs.load (std::memory_order_relaxed))
            maxGapNs.store (gapNs, std::memory_order_relaxed);
        if ((double) gapNs > 1.5e9 * (double) numSamples / sr)
            lateCallbacks.fetch_add (1, std::memory_order_relaxed);
    }
    lastCallbackTicks = startTicks;

    if (numSamples <= bufferCapacity && sr > 0.0)
    {
        if (loopbackMode.load())
        {
            const int inCh = juce::jmin (loopbackInput.load(), numInputChannels - 1);
            const float* in = (inCh >= 0 && inputChannelData[inCh] != nullptr) ? inputChannelData[inCh] : nullptr;
            runLoopback (in, outputChannelData, numOutputChannels, numSamples);
        }
        else
        {
            rig.graph().process (inputChannelData, numInputChannels, outputChannelData, numOutputChannels, numSamples);
        }

        // The tuner listens to the dry input. If the queue is full (nobody is reading), samples are dropped.
        const bool tuning = tunerOn.load (std::memory_order_relaxed);
        if (tuning)
        {
            const int ch = tunerChannel.load (std::memory_order_relaxed);
            if (ch >= 0 && ch < numInputChannels && inputChannelData[ch] != nullptr)
            {
                int start1, size1, start2, size2;
                tunerFifo.prepareToWrite (numSamples, start1, size1, start2, size2);
                if (size1 > 0) juce::FloatVectorOperations::copy (tunerQueue.data() + start1, inputChannelData[ch], size1);
                if (size2 > 0) juce::FloatVectorOperations::copy (tunerQueue.data() + start2, inputChannelData[ch] + size1, size2);
                tunerFifo.finishedWrite (size1 + size2);
            }
        }

        // Fade applied to every output, used around model and IR swaps, and to mute while tuning.
        safety.setTargetValue (tuning ? 0.0f : rig.fadeTarget.load());
        if (safety.isSmoothing() || safety.getTargetValue() != 1.0f)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const float g = safety.getNextValue();
                for (int c = 0; c < numOutputChannels; ++c)
                    if (outputChannelData[c] != nullptr)
                        outputChannelData[c][i] *= g;
            }
        }

        // Master output volume, ramped from the last block's gain so a fader move never clicks. Not in the
        // loopback test, whose click must reach the input at a known level.
        if (! loopbackMode.load())
        {
            for (int c = 0; c < juce::jmin (numOutputChannels, maxOutputs); ++c)
            {
                const float target = masterGain[(size_t) c].load (std::memory_order_relaxed);
                float& last = appliedGain[(size_t) c];

                if (outputChannelData[c] != nullptr && (target != 1.0f || last != 1.0f))
                {
                    const float step = (target - last) / (float) numSamples;
                    for (int i = 0; i < numSamples; ++i)
                        outputChannelData[c][i] *= last + step * (float) (i + 1);
                }

                last = target;
            }
        }

        for (int c = 0; c < juce::jmin (numOutputChannels, maxOutputs); ++c)
            if (outputChannelData[c] != nullptr)
                outputMeters[(size_t) c].push (outputChannelData[c], numSamples);
    }

    const auto elapsedTicks = juce::Time::getHighResolutionTicks() - startTicks;
    const auto ns = (uint64_t) (juce::Time::highResolutionTicksToSeconds (elapsedTicks) * 1.0e9);

    blocks.fetch_add (1, std::memory_order_relaxed);
    sumNs.fetch_add (ns, std::memory_order_relaxed);

    if (ns > maxNs.load (std::memory_order_relaxed))
        maxNs.store (ns, std::memory_order_relaxed);

    if (sr > 0.0 && (double) ns > 1.0e9 * (double) numSamples / sr)
        overruns.fetch_add (1, std::memory_order_relaxed);
}

int AudioEngine::readTunerSamples (float* dest, int max)
{
    int start1, size1, start2, size2;
    tunerFifo.prepareToRead (juce::jmin (max, tunerFifo.getNumReady()), start1, size1, start2, size2);
    if (size1 > 0) juce::FloatVectorOperations::copy (dest, tunerQueue.data() + start1, size1);
    if (size2 > 0) juce::FloatVectorOperations::copy (dest + size1, tunerQueue.data() + start2, size2);
    tunerFifo.finishedRead (size1 + size2);
    return size1 + size2;
}

void AudioEngine::runLoopback (const float* in, float* const* out, int numOut, int n)
{
    // Sends a short click once a second on one output and counts samples until
    // it shows up on the chosen input. Cable that output to that input.
    const int outCh = juce::jmin (loopbackOutput.load(), numOut - 1);
    const double sr = sampleRate.load();
    const int interval = (int) sr;
    const int timeout = (int) (sr * 0.5);

    for (int i = 0; i < n; ++i)
    {
        if (loopCounter == 0)
            sinceFire = 0;
        else if (sinceFire >= 0)
            ++sinceFire;

        if (outCh >= 0 && out[outCh] != nullptr)
            out[outCh][i] = (loopCounter < 8) ? 0.25f : 0.0f;

        if (sinceFire > 0 && in != nullptr && std::abs (in[i]) > 0.05f)
        {
            loopLast = sinceFire;
            loopSum += sinceFire;
            loopCount.fetch_add (1);
            if (sinceFire < loopMin.load()) loopMin = sinceFire;
            if (sinceFire > loopMax.load()) loopMax = sinceFire;
            sinceFire = -1;
        }
        else if (sinceFire > timeout)
        {
            sinceFire = -1;
        }

        if (++loopCounter >= interval)
            loopCounter = 0;
    }
}
