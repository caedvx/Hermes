# Record of processing

What Hermes does with personal data, kept as GDPR Article 30 asks. The privacy policy says the same to users. Change both when the server changes.

Controller: CAEDVX, caedvx@proton.me. No data protection officer.

| Activity | People | Data | Purpose and basis | Who gets it | Kept |
|---|---|---|---|---|---|
| Accounts and sign-in | Users | Mail address, hashed codes and sessions, counts of codes | Contract, 6(1)(b); limits, 6(1)(f) | Cloudflare | Until deletion; codes 10 minutes, counts 2 days, sessions a year from last use |
| Friends and sharing | Users who share | Name, friends, sessions, routes, sets, notes, claps, comments, challenges, plans | Contract, 6(1)(b); consent for health data, 9(2)(a) | Friends, Cloudflare | Until removed; 1,000 latest sessions, challenges 7 days after the end, plans 6 hours after |
| AI coach | Invited users who allow it | Workouts, latest gym days, sets per muscle, the talk; cost per month | Consent, 6(1)(a) and 9(2)(a) | OpenAI, Cloudflare | Nothing here but the cost; up to 30 days at OpenAI |
| Reports and bars | Users, those reported | What was reported, by whom, about whom; hash of barred addresses | Safety, 6(1)(f); DSA duties, 6(1)(c) | Cloudflare | 180 days; bars while they stand |
| Requests for early access and support | Those who write | Mail address, what they write | Interest in answering, 6(1)(f) | Proton | Until the matter is over |
| Website and server traffic | Visitors | IP address | Delivery and security, 6(1)(f) | Cloudflare | Not kept by us |

**Transfers:** Cloudflare and OpenAI are American; Data Privacy Framework and standard contractual clauses. Proton is Swiss; adequacy decision. The database is in Western Europe.

**Security:** TLS; codes keyed-hashed and session keys hashed; limits per address and account; logs hold errors only; secrets are kept in Cloudflare, not in the code.

## When something happens

- **A report arrives** by mail: `server/reports` shows it. Remove what breaks the terms with `--remove`, or close and bar the account with `--bar`. Write to the person: what was done, which rule, and that they can answer. Then `--done`.
- **Someone asks for their data or its deletion:** answer from the same address within a month. Check that they write from the account's address.
- **Data leaks:** write down what, when and who. Tell IMY within 72 hours unless it is unlikely to harm anyone, and the people themselves if the risk is high.
