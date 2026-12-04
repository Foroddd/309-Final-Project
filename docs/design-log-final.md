# Final Project Design Log
**Author:** Ford Scott **P2 code used:** my own **P3 code used:** my own
**Tools used:** Used Claude mostly for creating the suite of tests, specifically the ideas for each test and review on how test cases work. Also generated several text based BST diagrams. Also used Claude for ideas on needed helpers/functions. 


## 1. LRU Cache: Why get and put Are O(1)

The cache uses an unordered_map and a doubly linked list. The map finds nodes, while the list tracks which items were used most recently.

(a) get on an existing node: A hash lookup finds the node. It is removed from its current position and moved to the front of the list.

(b) put with a new key when full: The last node (least recently used) is removed and deleted. The new node is then added to the front

Both operations use a fixed number of pointer updates and at most two hash operations. Neither needs to walk through the list, so both are expected O(1)

## 2. Heap and top_k

top_k uses a min-heap that holds the best k items found so far. Each item takes at most O(log k) time to add or remove. The total time is O(n log k), with O(k) extra space. Sorting the entire list takes O(n log n).

With 100,000 random integers, top_k with k = 10 took 0.055 ms, compared to 4.1 ms for std::sort, making it about 75 times faster

## 3. BST Height

Inserting IDs 1–1000 in order produced a height of 1000. Shuffling the same IDs produced a height of 25

Since each new ID is larger than the previous ones, ordered insertion creates a long chain of right children instead of a balanced tree. This makes find, insert, and remove O(n) instead of O(log n). Shuffling the IDs produces a much shorter tree.

A self-balancing tree, such as an AVL tree, would prevent this by using rotations after insertions and removals.

## 4. Three Colors in DFS

DFS uses three colors to detect cycles. Gray nodes are still being explored, so reaching one means there is a cycle. Black nodes are finished, so reaching one does not mean there is a cycle.

For example, in the diamond graph a>b, a>c, b>d, c>d, both paths reach d. A two-color DFS could mistake this for a cycle because d was already visited. A three-color DFS recognizes that d is finished and skips it.

## 5. Inverted Index vs. Linear Scan

| Documents | Index (ms/query) | Linear (ms/query) |
| 100 | 0.0143 | 3.8729 |
| 1,000 | 0.0340 | 33.3916 |
| 5,000 | 0.0804 | 154.0944 |

## 6. Threat Model

The default policy blocks common shell operators, rejects programs outside the allowlist, blocks obvious rm -rf commands, asks for confirmation before build or run tools, and limits commands to five per minute.

However, it does not fully control what allowed programs can do. For example, python3 -c can run arbitrary code without using a blocked pattern. Tools like make and git can also execute code after confirmation. Meanwhile, cat, grep, and head can read sensitive files without confirmation.

## 7. What I Would Design Differently

I would make the rules simpler instead of checking the whole command at once. For example, I would stop python3 from using -c, only allow certain git commands, and keep file access inside the project folder.

This would make it harder for the program to run dangerous commands or access files it should not