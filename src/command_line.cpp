#include "command_line.hpp"
#include "../third_party/cxxopts/cxxopts.hpp"

#include <iostream>
#include <stdexcept>

CommandLine parseCommandLine(int argc, char** argv) {
    CommandLine cmd;
    cxxopts::Options options("toyfix", "ToyFix scene editor and Interactive player");
    options.positional_help("[project.toyfix]");
    options.add_options()
        ("scene", "Project to open", cxxopts::value<std::string>(), "FILE")
        ("i,interactive", "Start the project in Interactive mode without recording")
        ("mouse-camera", "Enable Interactive mouse pan, orbit and zoom (default)")
        ("no-mouse-camera", "Disable Interactive mouse pan, orbit and zoom")
        ("disable-save-warning", "Discard unsaved changes without prompting when closing the window")
        ("info", "Print render dimensions, frame rate and frame count")
        ("raw", "Write rendered RGB frames to standard output")
        ("live-id", "Use this live control window ID", cxxopts::value<std::string>(), "ID")
        ("h,help", "Show command-line help");
    options.parse_positional("scene");
    const auto args = options.parse(argc, argv);
    if (args["help"].as<bool>()) {
        std::cout << options.help() << '\n';
        cmd.help = true;
        return cmd;
    }
    if (!args.unmatched().empty() || args.count("scene") > 1)
        throw std::invalid_argument("Specify at most one project");
    if (args.count("scene")) cmd.scene = std::filesystem::absolute(std::filesystem::u8path(args["scene"].as<std::string>()));
    if (args.count("live-id")) cmd.liveId = args["live-id"].as<std::string>();
    cmd.disableSaveWarning = args["disable-save-warning"].as<bool>();
    cmd.info = args["info"].as<bool>();
    cmd.raw = args["raw"].as<bool>();
    cmd.interactive = args["interactive"].as<bool>();
    if ((cmd.info || cmd.raw || cmd.interactive) && cmd.scene.empty())
        throw std::invalid_argument("Specify a project for --info, --raw or --interactive");
    if (args.count("mouse-camera") && args.count("no-mouse-camera"))
        throw std::invalid_argument("Choose either --mouse-camera or --no-mouse-camera");
    if (cmd.info || cmd.raw) {
        if ((cmd.info && cmd.raw) || cmd.interactive || cmd.liveId || args.count("mouse-camera") || args.count("no-mouse-camera"))
            throw std::invalid_argument("--info and --raw each run on their own");
    }
    if (args.count("mouse-camera")) cmd.mouseCamera = args["mouse-camera"].as<bool>();
    if (args.count("no-mouse-camera")) cmd.mouseCamera = !args["no-mouse-camera"].as<bool>();
    return cmd;
}
