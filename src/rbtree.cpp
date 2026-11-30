// libstdc++'s red-black tree helpers, which the guest's std::map and std::set
// call. A port of GCC's tree.cc over guest memory: a node is
// { int color; node *parent, *left, *right; } and the tree's header node holds
// the root (parent), the leftmost (left) and the rightmost (right) nodes.
#include "emu.h"

namespace {

enum { kRed = 0, kBlack = 1 };

// A field of a guest node; reads and writes guest memory
struct Field {
	gaddr at;
	operator gaddr() const { return emu::r32(at); }
	Field &operator=(gaddr v) {
		emu::w32(at, v);
		return *this;
	}
	Field &operator=(const Field &f) { return *this = (gaddr)f; }
};
Field color(gaddr n) { return {n}; }
Field parent(gaddr n) { return {n + 4}; }
Field left(gaddr n) { return {n + 8}; }
Field right(gaddr n) { return {n + 12}; }

gaddr minimum(gaddr x) {
	while (left(x) != 0)
		x = left(x);
	return x;
}
gaddr maximum(gaddr x) {
	while (right(x) != 0)
		x = right(x);
	return x;
}

void rotateLeft(gaddr x, Field root) {
	gaddr y = right(x);
	right(x) = left(y);
	if (left(y) != 0)
		parent(left(y)) = x;
	parent(y) = parent(x);
	if (x == root)
		root = y;
	else if (x == left(parent(x)))
		left(parent(x)) = y;
	else
		right(parent(x)) = y;
	left(y) = x;
	parent(x) = y;
}

void rotateRight(gaddr x, Field root) {
	gaddr y = left(x);
	left(x) = right(y);
	if (right(y) != 0)
		parent(right(y)) = x;
	parent(y) = parent(x);
	if (x == root)
		root = y;
	else if (x == right(parent(x)))
		right(parent(x)) = y;
	else
		left(parent(x)) = y;
	right(y) = x;
	parent(x) = y;
}

gaddr increment(gaddr x) {
	if (right(x) != 0) {
		x = minimum(right(x));
	} else {
		gaddr y = parent(x);
		while (x == right(y)) {
			x = y;
			y = parent(y);
		}
		if (right(x) != y)
			x = y;
	}
	return x;
}

gaddr decrement(gaddr x) {
	if (color(x) == kRed && parent(parent(x)) == x) {
		x = right(x); // the header: its predecessor is the rightmost node
	} else if (left(x) != 0) {
		x = maximum(left(x));
	} else {
		gaddr y = parent(x);
		while (x == left(y)) {
			x = y;
			y = parent(y);
		}
		x = y;
	}
	return x;
}

void insertAndRebalance(bool insertLeft, gaddr x, gaddr p, gaddr header) {
	Field root = parent(header);
	parent(x) = p;
	left(x) = 0;
	right(x) = 0;
	color(x) = kRed;
	if (insertLeft) {
		left(p) = x; // also makes leftmost = x when p == header
		if (p == header) {
			root = x;
			right(header) = x;
		} else if (p == left(header)) {
			left(header) = x;
		}
	} else {
		right(p) = x;
		if (p == right(header))
			right(header) = x;
	}
	while (x != root && color(parent(x)) == kRed) {
		gaddr xpp = parent(parent(x));
		if (parent(x) == left(xpp)) {
			gaddr y = right(xpp);
			if (y && color(y) == kRed) {
				color(parent(x)) = kBlack;
				color(y) = kBlack;
				color(xpp) = kRed;
				x = xpp;
			} else {
				if (x == right(parent(x))) {
					x = parent(x);
					rotateLeft(x, root);
				}
				color(parent(x)) = kBlack;
				color(xpp) = kRed;
				rotateRight(xpp, root);
			}
		} else {
			gaddr y = left(xpp);
			if (y && color(y) == kRed) {
				color(parent(x)) = kBlack;
				color(y) = kBlack;
				color(xpp) = kRed;
				x = xpp;
			} else {
				if (x == left(parent(x))) {
					x = parent(x);
					rotateRight(x, root);
				}
				color(parent(x)) = kBlack;
				color(xpp) = kRed;
				rotateLeft(xpp, root);
			}
		}
	}
	color(root) = kBlack;
}

// Unlinks z and returns the node to free
gaddr rebalanceForErase(gaddr z, gaddr header) {
	Field root = parent(header), leftmost = left(header), rightmost = right(header);
	gaddr y = z, x = 0, xParent = 0;
	if (left(y) == 0) {
		x = right(y);
	} else if (right(y) == 0) {
		x = left(y);
	} else {
		y = minimum(right(y));
		x = right(y);
	}
	if (y != z) {
		// z has two children: y, its successor, takes its place
		parent(left(z)) = y;
		left(y) = left(z);
		if (y != right(z)) {
			xParent = parent(y);
			if (x)
				parent(x) = parent(y);
			left(parent(y)) = x;
			right(y) = right(z);
			parent(right(z)) = y;
		} else {
			xParent = y;
		}
		if (root == z)
			root = y;
		else if (left(parent(z)) == z)
			left(parent(z)) = y;
		else
			right(parent(z)) = y;
		parent(y) = parent(z);
		gaddr c = color(y);
		color(y) = color(z);
		color(z) = c;
		y = z;
	} else {
		xParent = parent(y);
		if (x)
			parent(x) = parent(y);
		if (root == z)
			root = x;
		else if (left(parent(z)) == z)
			left(parent(z)) = x;
		else
			right(parent(z)) = x;
		if (leftmost == z)
			leftmost = right(z) == 0 ? (gaddr)parent(z) : minimum(x);
		if (rightmost == z)
			rightmost = left(z) == 0 ? (gaddr)parent(z) : maximum(x);
	}
	if (color(y) != kRed) {
		while (x != root && (x == 0 || color(x) == kBlack)) {
			if (x == left(xParent)) {
				gaddr w = right(xParent);
				if (color(w) == kRed) {
					color(w) = kBlack;
					color(xParent) = kRed;
					rotateLeft(xParent, root);
					w = right(xParent);
				}
				if ((left(w) == 0 || color(left(w)) == kBlack) && (right(w) == 0 || color(right(w)) == kBlack)) {
					color(w) = kRed;
					x = xParent;
					xParent = parent(xParent);
				} else {
					if (right(w) == 0 || color(right(w)) == kBlack) {
						color(left(w)) = kBlack;
						color(w) = kRed;
						rotateRight(w, root);
						w = right(xParent);
					}
					color(w) = color(xParent);
					color(xParent) = kBlack;
					if (right(w))
						color(right(w)) = kBlack;
					rotateLeft(xParent, root);
					break;
				}
			} else {
				gaddr w = left(xParent);
				if (color(w) == kRed) {
					color(w) = kBlack;
					color(xParent) = kRed;
					rotateRight(xParent, root);
					w = left(xParent);
				}
				if ((right(w) == 0 || color(right(w)) == kBlack) && (left(w) == 0 || color(left(w)) == kBlack)) {
					color(w) = kRed;
					x = xParent;
					xParent = parent(xParent);
				} else {
					if (left(w) == 0 || color(left(w)) == kBlack) {
						color(right(w)) = kBlack;
						color(w) = kRed;
						rotateLeft(w, root);
						w = left(xParent);
					}
					color(w) = color(xParent);
					color(xParent) = kBlack;
					if (left(w))
						color(left(w)) = kBlack;
					rotateRight(xParent, root);
					break;
				}
			}
		}
		if (x)
			color(x) = kBlack;
	}
	return y;
}

} // namespace

IMPORT(_ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base) { c.ret(increment(c.arg(0))); }
IMPORT(_ZSt18_Rb_tree_incrementPKSt18_Rb_tree_node_base) { c.ret(increment(c.arg(0))); }
IMPORT(_ZSt18_Rb_tree_decrementPSt18_Rb_tree_node_base) { c.ret(decrement(c.arg(0))); }
IMPORT(_ZSt18_Rb_tree_decrementPKSt18_Rb_tree_node_base) { c.ret(decrement(c.arg(0))); }
IMPORT(_ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_) {
	insertAndRebalance((uint8_t)c.arg(0) != 0, c.arg(1), c.arg(2), c.arg(3));
}
IMPORT(_ZSt28_Rb_tree_rebalance_for_erasePSt18_Rb_tree_node_baseRS_) {
	c.ret(rebalanceForErase(c.arg(0), c.arg(1)));
}
