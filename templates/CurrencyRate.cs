using System;

namespace RhyolitePos.Models;

public class CurrencyRate
{
    public Guid Id { get; set; }
    public DateTime CreatedAt { get; set; }
    public decimal SellingRate { get; set; }
    public decimal BuyingRate { get; set; }
}