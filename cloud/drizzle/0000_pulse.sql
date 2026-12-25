CREATE TABLE lessons (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  subject TEXT NOT NULL,
  collected INTEGER NOT NULL,
  payload TEXT NOT NULL,
  UNIQUE(subject,collected)
);
--> statement-breakpoint
CREATE INDEX lesson_topic ON lessons(subject, id DESC);
--> statement-breakpoint
CREATE TABLE frontier (
  subject TEXT PRIMARY KEY, parent TEXT NOT NULL, score INTEGER NOT NULL
);
--> statement-breakpoint
CREATE TABLE clock (
  id INTEGER PRIMARY KEY, due INTEGER NOT NULL, failures INTEGER NOT NULL
);
