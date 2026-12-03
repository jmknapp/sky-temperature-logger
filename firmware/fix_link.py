Import("env")
from os.path import join, isdir

platform = env.PioPlatform()
try:
    framework = platform.get_package_dir("framework-arduinoadafruitnrf52")
except Exception:
    framework = None

if framework:
    crypto = join(
        framework,
        "libraries",
        "Adafruit_nRFCrypto",
        "src",
        "cortex-m4",
        "fpv4-sp-d16-hard",
    )
    if isdir(crypto):
        env.Append(LIBPATH=[crypto])
