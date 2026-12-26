"""The terminal must route a whole message before either fact store sees it."""
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()

with tempfile.TemporaryDirectory() as tmp:
    state = Path(tmp).resolve() / "profile"
    env = dict(os.environ, HOME=tmp, PULSE_HOME=str(state), PULSE_ARCHIVE=str(state / "unused.db"))

    def chat(*lines, flags=()):
        cp = subprocess.run([binary, *flags], env=env, input="\n".join(lines) + "\n",
                            text=True, capture_output=True, timeout=180, check=True)
        assert not cp.stderr, cp.stderr
        return cp.stdout.strip()

    def saved():
        with sqlite3.connect(state / "memory.db") as db:
            return (db.execute("SELECT * FROM chat").fetchall(),
                    db.execute("SELECT id,subject,rel,object,polarity,seen FROM fact").fetchall())

    def grounded(out):
        for wrong in ("Greenfield", "unverified", "Experimental text", "I'll remember",
                      "Observation #", "Updated.", "Learned “"):
            assert wrong not in out, (wrong, out)

    transcript = ("hi how are you", "tell me about you", "i want you to what is you doing right now")
    empty = "No saved chat memories.\nNo saved observations."
    for mode in ((), ("--compact",), ("--core",)):
        out = chat(*transcript, "/memory", "/facts", flags=mode)
        grounded(out)
        assert "ready to help" in out and "I'm Pulse" in out and "reading your message" in out, out
        assert out.endswith(empty), out
        assert chat("/memory", "/facts", flags=mode) == empty
        assert saved() == ([], [])

    out = chat("HEY, Pulse! How   are you doing today??", "i’m good, thanks",
               "Could you please tell me a little about yourself?", "what r u doing rn",
               "what can you do", "can you tell me what is 12 + 7?", "double that",
               "How do you learn?", "thank you", "/memory", "/facts")
    grounded(out)
    for expected in ("ready to help", "Glad to hear", "I'm Pulse", "reading your message",
                     "math", "\n19\n38\n", "wording", "welcome", empty):
        assert expected in out, (expected, out)
    assert saved() == ([], [])

    out = chat("Let's talk about chess", "the basics", "/new", "tell me more",
               "could you add 25 and 9?", "Why are you saving my questions?", "what you can do",
               "What is your real name?", "I feel confused", "/memory", "/facts")
    grounded(out)
    assert out.count("chess")==2 and "34" in out and "word patterns" in out and "math" in out, out
    assert "I'm Pulse" in out and "feel that way" in out and out.endswith(empty), out
    assert saved() == ([], [])
    out = chat("Hi, I am Nora", "I am fine what about you?", "I'm feeling tired", "/memory", "/facts")
    assert "Hi!" in out and "Glad to hear" in out and "sorry to hear" in out and out.endswith(empty), out

    # "pls " expands to "tell me ". Exercise exactly 2047 bytes and one past
    # that limit under the sanitizer. Neither question should become a fact.
    limit = 2047 - len("tell me about ")
    out = chat("pls about " + "x" * limit, "/why",
               "pls about " + "x" * (limit + 1), "/why", "/memory", "/facts",
               flags=("--compact", "--temporary"))
    assert out.count("No supported answer") == 2 and out.endswith(empty), out

    # Memory writes are still possible for actual teaching and explicit corrections.
    chat("Hi, my name is Ada.", "My keys are in the bag. The bag is in the car.",
         "Pip is a robin. A robin is a bird. A bird can fly.", "Teach What does CPU mean? = processor")
    before = saved()
    assert len(before[0]) == 1 and len(before[1]) == 3, before[1]
    out = chat("Hey, what's my name?", "tell me about my keys", "Can Pip fly?", "/why",
               "What does CPU mean?", "Hi", "What do you know about me?")
    for expected in ("Ada", "in the car", "Inferred", "bird can fly", "processor", "Hi, Ada"):
        assert expected in out, (expected, out)
    assert saved() == before
    out = chat("What can you remember?", "What can you tell me about my keys?", "What can you remember about me?")
    assert out.count("Ada")==2 and out.count("in the car")>=2 and "lack evidence" not in out, out
    assert saved()==before
    out = chat("Pip can fly?", "is it true that Pip is a robin", "do you know if Pip can fly")
    assert out.count("Inferred from your examples")==2 and "Direct observation." in out, out
    assert saved()==before

    tricky = (
        "What is a bird", "i was wondering if a robin can swim", "explain why a duck can fly",
        "Pip is a robin?", "Pip can fly?", "Pip cannot fly?", "Pip is not a robin?",
        "Pip is a robin right", "Pip is a robin isn't he", "maybe Pip can swim",
        "Do you think Pip is a fish", "Which bird can swim", "where is a box",
        "Hi, my name is Sam?", "hey how are you", "My name is Sam?",
        "I want you to remember my name is Sam", "can you tell me my name is Sam",
        "my keys are in the drawer?", "Can you remember my name?", "Forget my name?",
        "Actually, my name is Bob?", "Mira is a pilot. Where does she live?",
        "Birds can fly. Which birds can fly", "Tell me about your school",
        "Is there a way I can learn faster", "I want to know why my tea is cold",
        "/solve Pip can swim.", "/solve /forget 1", "please /forget 1",
        "My name is Sam？", "My name is Sam؟", "tell me " + "something " * 70,
    )
    for mode in ((), ("--compact",), ("--core",)):
        out = chat(*tricky, flags=mode)
        grounded(out)
        assert saved() == before, mode
        assert "Ada" in chat("what is my name", flags=mode)
    for query in ("Who painted the imaginary Zorplax lighthouse?",
                  "/solve Where is the fictional town of Qvxx?", "explain qwpxj"):
        out = chat(query, "/why")
        grounded(out)
        assert "No supported answer" in out, out
    chat("What is the comet color?", "/correct copper")
    assert "copper" in chat("What is the comet color?")
    assert saved() == before
    print("Conversation, temporary questions, persistence, explicit teaching and grounded fallback passed.")
