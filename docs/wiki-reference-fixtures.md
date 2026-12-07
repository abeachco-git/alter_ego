# C1 representative source fixtures

Reduced projections of owner-supplied live responses, not complete wire bodies. C2b reconstructs minimal executable envelopes in `tests/WikiReferenceFixtures.h`, preserving source descriptors/fields and adjusting fixture counts; synthetic mutations run in `persistence.wiki_reference`. Original full capture was independently parsed during C1; projection omissions are intentional, not examples of source omission. Preserve exact field types and source keys in later wire fixtures; these small examples are sufficient for offline contract development, not completeness claims. Synthetic mutations are labeled separately. No production code or CI inputs are changed in C1. C2c reference-resource projections remain separate from the C2b relationship fixtures.

## Vendor offer and container projection

```json
{
  "vendor": {
    "sourceKey": "Basic Magnetite Exchange Operative#vendor15",
    "printouts": {
      "Sells item": [
        {
          "fulltext": "Chest of Raider's One-Handed Weapons",
          "namespace": 0,
          "exists": "1"
        }
      ],
      "Item ID": [
        86151
      ],
      "Has vendor": [
        {
          "fulltext": "Basic Magnetite Exchange Operative",
          "namespace": 0,
          "exists": "1"
        }
      ],
      "Location": [
        {
          "fulltext": "Lion's Arch Aerodrome",
          "namespace": 0,
          "exists": "1"
        }
      ],
      "Vendor availability": [
        "Current"
      ],
      "Offer availability": [
        "Current"
      ],
      "Has item quantity": [
        1
      ],
      "Has item cost": [
        {
          "Has item value": {
            "label": "Has item value",
            "key": "Has_item_value",
            "typeid": "_txt",
            "item": [
              "150000"
            ]
          },
          "Has item currency": {
            "label": "Has item currency",
            "key": "Has_item_currency",
            "typeid": "_txt",
            "item": [
              "Coin"
            ]
          }
        },
        {
          "Has item value": {
            "label": "Has item value",
            "key": "Has_item_value",
            "typeid": "_txt",
            "item": [
              "250"
            ]
          },
          "Has item currency": {
            "label": "Has item currency",
            "key": "Has_item_currency",
            "typeid": "_txt",
            "item": [
              "Magnetite Shard"
            ]
          }
        }
      ],
      "Has vendor section": [
        "General"
      ]
    },
    "meta": {
      "count": 5,
      "offset": 0,
      "time": "0.165094",
      "hash": "744d92e8233b3d8163381810d0f7d6db"
    }
  },
  "container": {
    "sourceKey": "Chest of Raider's One-Handed Weapons#contains29",
    "printouts": {
      "Contains item": [
        {
          "fulltext": "Assaulter's Blade",
          "namespace": 0,
          "exists": "1"
        }
      ],
      "Item ID": [
        85825
      ],
      "Has contained item quantity": [
        "1"
      ],
      "Has contained item chance": [
        "Choice"
      ],
      "Has contained item notes": [],
      "Has availability": []
    },
    "meta": {
      "count": 1,
      "offset": 0,
      "time": "0.045134",
      "hash": "834d1416b268e3034fc6bd64c82c3ba4"
    }
  }
}
```

## Collection projection

```json
{
  "query-continue-offset": 20,
  "meta": {
    "count": 20,
    "offset": 0,
    "time": "0.041962",
    "hash": "bf49f6b6e9cb031baf1f74e2f019b5a0"
  },
  "sourceKey": "Luminescent Boots",
  "printouts": {
    "Has context": [
      "Skin"
    ],
    "Has game id": [
      5731
    ],
    "Is part of collection": [
      {
        "fulltext": "Bioluminescence",
        "namespace": 0,
        "exists": "1"
      }
    ],
    "Collection ID": [],
    "Has skin": [],
    "Skin ID": []
  }
}
```

## Reference source projections

```json
{
  "kind": "reduced source evidence",
  "pages": [
    {
      "title": "Template:Daily Fractal Schedule",
      "pageid": 200492,
      "revid": 3222797,
      "timestamp": "2026-12-02T17:57:02Z",
      "firstRows": [
        "Nightmare, Snowblind, Volcanic",
        "Aetherblade, Thaumanova Reactor, Uncategorized",
        "Chaos, Cliffside, Twilight Oasis"
      ],
      "dependency": "day of year index"
    },
    {
      "title": "Template:Daily Recommended Fractal Schedule",
      "pageid": 227687,
      "revid": 3222811,
      "timestamp": "2026-12-02T18:00:01Z",
      "firstRows": [
        "2,37,53",
        "6,28,61",
        "10,32,65"
      ],
      "dependency": "day of year index"
    },
    {
      "title": "Template:Daily Raid Bounties",
      "pageid": 412854,
      "revid": 3222810,
      "cycleLengths": [
        6,
        12,
        12,
        6
      ]
    },
    {
      "title": "Template:Fractal info",
      "pageid": 276231,
      "revid": 3195627,
      "lines": [
        "  | Aetherblade          = 14, 45, 65, 92",
        "  | 14 | 45 | 65 | 92 = Aetherblade"
      ]
    },
    {
      "title": "Widget:Event timer/data.json",
      "pageid": 386688,
      "revid": 3217039,
      "groupCount": 45,
      "segmentCount": 151,
      "group": {
        "key": "core-dn",
        "category": "Core Tyria",
        "name": "Day and night",
        "segments": {
          "1": {
            "name": "Day",
            "link": "Day and night"
          },
          "2": {
            "name": "Dusk",
            "link": "Day and night"
          },
          "3": {
            "name": "Night",
            "link": "Day and night"
          },
          "4": {
            "name": "Dawn",
            "link": "Day and night"
          }
        },
        "sequences": {
          "partial": [
            {
              "r": 3,
              "d": 25
            },
            {
              "r": 4,
              "d": 5
            }
          ],
          "pattern": [
            {
              "r": 1,
              "d": 70
            },
            {
              "r": 2,
              "d": 5
            },
            {
              "r": 3,
              "d": 40
            },
            {
              "r": 4,
              "d": 5
            }
          ]
        }
      }
    },
    {
      "title": "Wizard's Vault/List of objectives",
      "pageid": 368905,
      "revid": 3218121,
      "rows": [
        {
          "name": "Defeat 10 Enemies in the [[Castora]] Region",
          "description": "The Castora Region can be accessed with the Visions of Eternity expansion.",
          "astral acclaim": 10,
          "id": 276
        },
        {
          "name": "Defeat 10 Enemies in the [[Janthir]] Region",
          "description": "The Janthir Region can be accessed with the Janthir Wilds expansion.",
          "astral acclaim": 10,
          "id": 276
        }
      ]
    }
  ]
}
```

## Synthetic regression cases and qualification gates

| Mutation or case | Expected |
| --- | --- |
| Reverse vendor costs | Equivalent semantic offer, no artificial add/remove |
| Historical offer on current vendor | Retain historical route, not active |
| Missing vendor status or location | Unknown, not historical; portable vendor allowed |
| Missing numeric ID | Preserve qualified Wiki fact if independently supported; unresolved association |
| Multiple candidate IDs | Do not pick first, duplicate offer, or overwrite qualified mapping |
| Chained arrays with differing counts | No positional join |
| Missing cost field / malformed nested amount | No overwrite or restamp of prior qualified costs |
| Alias collision, unknown redirect | Reject unsupported identity mapping |
| Warning, API error, malformed response | No false readiness or removal |
| Partial collection / repeated continuation | No complete scope, no retirement |
| Empty result with count 0 | No authoritative removal without qualified source contract |
| Choice container | Not guaranteed |
| Unknown chance / hypothetical random or guaranteed shape | No inferred probability/guarantee; require source qualification |
| Explicit source-supported historical state | Retain useful current source fact; no price/version archive |
| Unavailable, partial or cancelled before transport | Retain prior age; no synthetic attempt on pre-transport cancel |
| New named event or day/night segment | Discover separately; classify before user-facing presentation |
| Duplicate objective ID 276 | Distinct contextual variants; no merge by ID alone |
| Changed declared rotation modulus / unmatched anchor | Coherent qualified replacement or retain prior; suppress unsupported forecasts |
| Cold offline/partial DB | All existing embedded fallback functionality survives; no extra acquisition embedded |
| Seed import and failed source refresh | Original ages, fresher local wins; independent ArenaNet/Wiki operations |
| Browse hundreds of records | No per-item Wiki request storm; bounded meaningful demand and coalescing |


C2b corrective synthetic cases extend `persistence.wiki_reference`: disjoint partial costs across and within reused ordinals must remain separately qualified, exact reservation cannot resolve competing partial alternatives, two source collection contexts sharing endpoint pages survive a repeated staged merge with independent ages, and stale/mixed-provenance cost-list markers cannot remove valid components. These are regression mutations, not new live source evidence.

## D1 owner-side source capture

[`tests/fixtures/wiki_d1_source_evidence.json`](../tests/fixtures/wiki_d1_source_evidence.json)
is a normalized development-only factual projection of the owner-supplied
partial archive and independently cross-checked retained vendor/API evidence.
It records body hashes, source revisions, exact representative offers,
resource classes, denomination evidence and unresolved cases. It is not a
raw response, current observation, executable replay input, runtime lookup
table or seed payload. The missing retrieval manifest is explicitly recorded;
no retrieval timestamp is fabricated from source revision time or filename.
See the [qualification and rights boundary](wiki-reference-source-contracts.md#owner-capture-2026-12-06--partial-source-qualification).
