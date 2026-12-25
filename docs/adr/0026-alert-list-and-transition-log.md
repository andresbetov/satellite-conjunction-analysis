# The alert list is a snapshot and the transitions are a log

Each live **screening run** rewrites the **alert list** and appends **alert transitions** and the **run summary** to a log. The same records are written to standard output. The **assessment store** remains the source of identity. The list and the log are not read by the next run. The list is replaced by writing a temporary file and renaming it, so a reader never sees a partial list.

## Considered options

- Standard output only. A transition that scrolled past is gone.
- Make the log the input to the next run. Identity would then have two sources beside the **assessment store**.
- Publish only through a graphical console.

## Consequences

- The **operator** can read the current **alert list** without watching the process, and can read last night's endings in the log.
- A supervisor can scrape standard output without becoming part of the domain.
- Restart rebuilds the **alert list** from the store on the next live run. It does not replay the log.
