CREATE TABLE jobs (
    id          bigserial PRIMARY KEY,
    repo        text NOT NULL,
    commit_sha  text NOT NULL,
    status      text NOT NULL DEFAULT 'queued'
                CHECK (status IN ('queued', 'running', 'passed', 'failed')),
    log         text NOT NULL DEFAULT '',
    created_at  timestamptz NOT NULL DEFAULT now(),
    finished_at timestamptz
);