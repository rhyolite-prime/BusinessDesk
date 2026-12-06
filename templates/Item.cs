using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class Item : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(150)]
        public string Name { get; set; }
        [MaxLength(500)]
        public string ShortDescription { get; set; }
        [MaxLength(1000)]
        public string FullDescription { get; set; }
        [MaxLength(250)]
        public string AdminComment { get; set; }
        public Guid MerchantId { get; set; }
        [MaxLength(100)]
        public string MerchantName { get; set; }
        [MaxLength(100)]
        public string Sku { get; set; }
        public List<string> Images { get; set; }
        public int StockQuantity { get; set; }
        public decimal OldSellingPrice { get; set; }
        public decimal SellingPrice { get; set; }
        public decimal CostPrice { get; set; }
        
        //shipping
        public bool IsShippingEnabled { get; set; }
        public decimal Weight { get; set; } //kgs
        public decimal Length { get; set; }
        public decimal Width { get; set; }
        public decimal Height { get; set; }
        public bool IsFreeShipping { get; set; }
        public bool ShipSeparately { get; set; }
        public Guid UomCodeId { get; set; }
        [MaxLength(50)]
        public string UomCode { get; set; }
        [MaxLength(50)]
        public string ItemQr { get; set; }
        public Guid CategoryId { get; set; }
        [MaxLength(100)]
        public string CategoryName { get; set; }
        
        [Column(TypeName = "jsonb")] public List<string> TagList { get; set; }
        public int MinimumCartQuantity { get; set; }
        public int MaximumCartQuantity { get; set; }
        public Guid BranchId { get; set; }
        [MaxLength(50)]
        public string BranchName { get; set; }
        
        public Guid ManufacturerId { get; set; }
        [MaxLength(100)]
        public string ManufacturerName { get; set; }
        [MaxLength(100)]
        public string ShelfLocation { get; set; }
        public bool IsPublished { get; set; }
        public bool AllowCustomerReviews { get; set; }
        
        public DateTime AvailableStartDate { get; set; }
        
        public DateTime AvailableEndDate { get; set; }
        public bool MarkAsNew { get; set; }
        public bool DisableBuyButton { get; set; }
        public bool DisableWishlistButton { get; set; }
        public bool AvailableForPreOrder { get; set; }
        public bool TaxExempt { get; set; }
        
        public bool NotReturnable { get; set; }
        
        public bool IsRental { get; set; }
        public bool IsService { get; set; }
        
        [Column(TypeName = "jsonb")] public List<ProductAttribute> ProductAttributes { get; set; }
        
        [MaxLength(999999999)]
        public string ProductSpecifications { get; set; } // as gzip html string
        
        //seo
        [MaxLength(100)]
        public string SearchEngineFriendlyPageName { get; set; }
        [MaxLength(100)]
        public string MetaTitle { get; set; }
        [MaxLength(100)]
        public string MetaKeywords { get; set; }
        [MaxLength(150)]
        public string MetaDescription { get; set; }
        public int TenantId { get; set; }
    }
}
