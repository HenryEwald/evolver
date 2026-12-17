#pragma once

// B1: the small public values of the command journal. Shell's interface
// names these; the record layout and its storage live in commandhistory.h.
namespace CommandHistory {
enum class Kind { Action, Console, Menu, Form, Editor, Agent, Camera, Startup, Reply, Display, SavedState, Seed };
enum class Dependency { None, Program, PrivateModel, Results };
enum class Replay { Command, Answer, StartingModel, Audit };
struct Record;
class Journal;
}
