from os.path import join
Import("env")
env.Append(LINKFLAGS=["-Wl,-Map," + join(env.subst("$BUILD_DIR"), "firmware.map")])
