using System;
using System.Collections.Generic;
using System.Linq;

// Only splits a Look that already passed the existing capture/verification path.
internal static class NpcLookLayerSelection
{
    internal static NpcLook SelectOverlay(this NpcLook confirmed, IEnumerable<string> categories)
    {
        if (confirmed == null) throw new ArgumentNullException("confirmed");
        if (categories == null) throw new ArgumentNullException("categories");
        var requested = new HashSet<string>(categories, StringComparer.Ordinal);
        if (requested.Count == 0 || requested.Any(category =>
            !LookLayer.Categories.Contains(category) || !confirmed.Layers.Any(layer => layer.Category == category)))
            throw new ArgumentException("Select one or more verified layers present in this look.", "categories");
        return new NpcLook(confirmed.Name,
            confirmed.Layers.Where(layer => requested.Contains(layer.Category)), true, confirmed.Saved);
    }
}