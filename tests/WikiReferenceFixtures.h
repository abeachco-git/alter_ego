#pragma once
// Reconstructed minimal envelopes from docs/wiki-reference-fixtures.md.
// Original C1 source fields retained; count adjusted to one included row.
// Guild Wars 2 Wiki source evidence, see source contracts for attribution.
namespace WikiFixtures {
inline constexpr const char* VendorFixture=R"JSON({
  "query": {
    "printrequests": [
      {
        "label": "",
        "key": "",
        "typeid": "_wpg",
        "mode": 2
      },
      {
        "label": "Sells item",
        "key": "Sells_item",
        "typeid": "_wpg",
        "mode": 1
      },
      {
        "label": "Item ID",
        "key": "Has_game_id",
        "typeid": "_num",
        "mode": 4,
        "chain": "Sells item.Has game id"
      },
      {
        "label": "Has vendor",
        "key": "Has_vendor",
        "typeid": "_wpg",
        "mode": 1
      },
      {
        "label": "Location",
        "key": "Located_in",
        "typeid": "_wpg",
        "mode": 4,
        "chain": "Has vendor.Located in"
      },
      {
        "label": "Vendor availability",
        "key": "Has_availability",
        "typeid": "_txt",
        "mode": 4,
        "chain": "Has vendor.Has availability"
      },
      {
        "label": "Offer availability",
        "key": "Has_availability",
        "typeid": "_txt",
        "mode": 1
      },
      {
        "label": "Has item quantity",
        "key": "Has_item_quantity",
        "typeid": "_num",
        "mode": 1
      },
      {
        "label": "Has item cost",
        "key": "Has_item_cost",
        "typeid": "_rec",
        "mode": 1
      },
      {
        "label": "Has vendor section",
        "key": "Has_vendor_section",
        "typeid": "_txt",
        "mode": 1
      }
    ],
    "results": {
      "Basic Magnetite Exchange Operative#vendor15": {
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
        "fulltext": "Basic Magnetite Exchange Operative#vendor15",
        "namespace": 0,
        "exists": "1"
      }
    },
    "meta": {
      "count": 1,
      "offset": 0,
      "hash": "744d92e8233b3d8163381810d0f7d6db"
    }
  }
})JSON";
inline constexpr const char* ContainerFixture=R"JSON({
  "query": {
    "printrequests": [
      {
        "label": "",
        "key": "",
        "typeid": "_wpg",
        "mode": 2
      },
      {
        "label": "Contains item",
        "key": "Contains_item",
        "typeid": "_wpg",
        "mode": 1
      },
      {
        "label": "Item ID",
        "key": "Has_game_id",
        "typeid": "_num",
        "mode": 4,
        "chain": "Contains item.Has game id"
      },
      {
        "label": "Has contained item quantity",
        "key": "Has_contained_item_quantity",
        "typeid": "_txt",
        "mode": 1
      },
      {
        "label": "Has contained item chance",
        "key": "Has_contained_item_chance",
        "typeid": "_txt",
        "mode": 1
      },
      {
        "label": "Has contained item notes",
        "key": "Has_contained_item_notes",
        "typeid": "_txt",
        "mode": 1
      },
      {
        "label": "Has availability",
        "key": "Has_availability",
        "typeid": "_txt",
        "mode": 1
      }
    ],
    "results": {
      "Chest of Raider's One-Handed Weapons#contains29": {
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
        "fulltext": "Chest of Raider's One-Handed Weapons#contains29",
        "namespace": 0,
        "exists": "1"
      }
    },
    "meta": {
      "count": 1,
      "offset": 0,
      "hash": "834d1416b268e3034fc6bd64c82c3ba4"
    }
  }
})JSON";
inline constexpr const char* CollectionFixture=R"JSON({
  "query": {
    "printrequests": [
      {
        "label": "",
        "key": "",
        "typeid": "_wpg",
        "mode": 2
      },
      {
        "label": "Has context",
        "key": "Has_context",
        "typeid": "_txt",
        "mode": 1
      },
      {
        "label": "Has game id",
        "key": "Has_game_id",
        "typeid": "_num",
        "mode": 1
      },
      {
        "label": "Is part of collection",
        "key": "Is_part_of_collection",
        "typeid": "_wpg",
        "mode": 1
      },
      {
        "label": "Collection ID",
        "key": "Has_game_id",
        "typeid": "_num",
        "mode": 4,
        "chain": "Is part of collection.Has game id"
      },
      {
        "label": "Has skin",
        "key": "Has_skin",
        "typeid": "_wpg",
        "mode": 1
      },
      {
        "label": "Skin ID",
        "key": "Has_game_id",
        "typeid": "_num",
        "mode": 4,
        "chain": "Has skin.Has game id"
      }
    ],
    "results": {
      "Luminescent Boots": {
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
        },
        "fulltext": "Luminescent Boots",
        "namespace": 0,
        "exists": "1"
      }
    },
    "meta": {
      "count": 1,
      "offset": 0,
      "hash": "bf49f6b6e9cb031baf1f74e2f019b5a0"
    }
  },
  "query-continue-offset": 20
})JSON";
}
