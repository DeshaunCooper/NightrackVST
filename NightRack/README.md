# Tonal Boy Audio • Night Rack 0.1
Free source preview for experimenting on recorded vocals. This is a separate plugin with its own IDs. It leaves Velvet alone.

## Mac
Quit Logic and FL. Extract NightRack into Downloads. With Xcode and CMake 3.22+ installed, run

    bash "$HOME/Downloads/NightRack/Build-Mac.command"

First build downloads JUCE 8.0.4. The script compiles, runs checks, backs up previous user-level NightRack bundles, installs the AU and VST3 in ~/Library/Audio/Plug-Ins and attempts auval. If registration lags, log out and back in, run auval -v aufx Nrk1 TbAu, then rescan in Logic Plug-in Manager. Look under Audio Units → Tonal Boy Audio → NightRack on an audio insert. For FL Studio use Manage plugins → Find installed plugins. No signed installer included. Mac steps unverified.
For other platforms use cmake -S . -B build -DCMAKE_BUILD_TYPE=Release then cmake --build build --config Release and ctest --test-dir build -C Release. Optional RACK_BUILD_AAX only configures an unsigned development target. No Pro Tools validation or signing. Review JUCE licensing before distribution.

## Audition
Use a duplicate vocal track, mute the original and loop a quiet verse into a loud hook. Start with conservative headphone volume. No limiter. Load a scene before tweaking because it resets all 25 parameters. Compare at matched perceived loudness using Output and the DAW loudness meter. Leave headroom.
- After Hours aims for a close, darker PARTYNEXTDOOR-style atmosphere. Bronze 47, softer highs and 330 ms filtered echoes. For a quarter note use 60000 divided by BPM within the control range.
- Front Row aims for a bright, forward Chris Brown-style lead. Glass 800, fast peak control and 108 ms slap. If S sounds jump out, back down Imprint or Air.
- Dry Booth uses Ivory 251 with the echo send at zero. Still processed. For dry comparison use host bypass or all five switches off with Output at 0 dB.
- Try 2–4 dB on Cobalt during peaks and 1–3 dB on Honey through phrases. Adjust Cobalt Input and Honey Reduction by ear. Cobalt Input has linked inverse trim. Honey Gain affects the compressed branch. GR displays show block peak reduction with visual decay and the optical reading is weighted by Blend. Dusk’s Active button controls echo only. Dusk bypass mutes the echo return only. Delay time changes bend pitch. Green lamps indicate enabled processing.
- These are production directions. No artist recordings, artist presets, pitch correction, voice conversion or voice cloning are included.

## Model notes and reference data
Fixed left-to-right chain, independent switches, persistent DAW state. The Slate rack screenshot informed the vertical layout and dedicated controls. Read the [FG-116 guide](https://docs.slatedigital.com/VMR/FG-116_Vintage.html) and [Trimmer guide](https://docs.slatedigital.com/VMR/Trimmer.html). No proprietary code, faceplate graphics, impulse responses or captured transfer functions used.

1. Capsule interpolates between input and three fixed EQ targets. Proximity is a separate 160 Hz band. No source mic cancellation, polar response, room reconstruction or tube capture. The [251](https://www.telefunken-elektroakustik.com/telefunken-celebrates-20th-anniversary/), [Peluso 22 47 SE](https://pelusomicrophonelab.com/22-47-se/) and [Sony C-800G](https://pro.sony/ue_US/products/studio-microphones/c-800g) inspired the voicings. Peluso selection is provisional.
2. Velvet uses the bundled DSP with Warm, 4x, full wet, unity input reference and static drive compensation.
3. Cobalt uses a stereo-linked feedforward peak detector and dB gain smoothing. [Bluey](https://blacklionaudio.com/en/products/bluey) inspired 4/8/12/20 ratios, 20–800 microsecond attack and 50–1200 ms release. No transformer or FET circuit identification.
4. Honey uses a 3 ms power detector, 10 ms attack, 60 ms fast recovery and a slower memory with 370 ms charge and 1.7 s recovery. Inspired by [UA optical history](https://help.uaudio.com/hc/en-us/articles/215779663-A-History-of-the-Teletronix-LA-2A-Leveling-Amplifier). These time constants are our design. No measured T4 cell.
5. Dusk filters repeats between 250 Hz and 3.9 kHz. Mono stays mono. Stereo stays linked in dynamics with separate echo buffers.

## Verification
Results.txt is from a Linux JUCE 8.0.4 test harness linked against existing JUCE objects. See Test.cpp for stimuli. Profile indices 0/1/2 correspond to Ivory/Bronze/Glass. Values are plugin output relative to sine input at full Imprint. Results are not measurements of microphones. Clean CMake and host builds remain unverified. Test actual vocal material, host bypass timing, parameter automation, allocation safety and UI scaling before release.

For calibration, capture the same performance simultaneously through a known source mic and each target at matched distance and angle. Document preamps, room, pattern and level. Align takes, estimate smoothed spectral differences across several singers, constrain boosts and blind-test on held-out voices. For compressors use stepped sine bursts at multiple levels, record gain curves and time to recover after short vs sustained bursts, then compare harmonics at matched output.
